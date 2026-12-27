"""Keep [[nodiscard]] on every public value-returning declaration in src/**/*.h.

A query's answer that nobody reads is a bug the compiler should warn about, so every public declaration
that returns a value carries [[nodiscard]]. These are exempt, because dropping their result is normal:
void, constructors and destructors, operators, deleted functions, creators that return a handle (QCPHandle, HandleFor),
chainable setters (a return of the enclosing class, or of an *Ops fluent handle), and the members of
private, protected and anonymous-namespace scopes.

The check reads each header with comments, string literals, preprocessor lines and the Q_* macros
removed. It walks the braces to know which statements are public members or namespace-scope functions,
then reads each one's return type and name. It does not catch:
- a trailing return type (`auto f() -> int`), which it reads as a constructor and skips;
- a member variable built with arguments (`Foo bar(baz);`), which looks like a function;
- a return type that is a macro other than the known specifiers, which it reads as the return type anyway.

Run from the repository root: python3 tests/check-nodiscard.py [root]
"""

import re
import sys
from dataclasses import dataclass
from pathlib import Path

# Each entry is (header, the declaration as written with whitespace collapsed, why it is allowed).
EXCEPTIONS = (
    (
        "src/alignment-group.h",
        "static QPointer<QCPAlignmentGroup> create(const QList<QCPHandle<QCPLayoutElement>>& members, "
        "QCP::MarginSides sides = QCP::msLeft | QCP::msRight)",
        "a creator: hands back the group it made",
    ),
    (
        "src/painting/line-extruder.h",
        "float appendPolylineWithDistance(std::span<const QPointF> points, float penWidth, "
        "const QColor& color, std::vector<float>& out, float startDistance = 0.0f, bool closed = false)",
        "returns the arc length for the next run, which a single run never needs",
    ),
    (
        "src/plottables/lane-layout.h",
        "int laneIndex(const QString& name)",
        "get-or-create: adds the lane when it is missing, so calling it alone is how a lane is made",
    ),
    (
        "src/plottables/lane-layout.h",
        "QVector<int> laneIndices(const QStringList& names)",
        "get-or-create: adds the missing lanes, so calling it alone is how lanes are made",
    ),
    (
        "src/core.h",
        "Q_INVOKABLE int clearPlottables()",
        "action; the count is a by-product",
    ),
    (
        "src/core.h",
        "Q_INVOKABLE int clearGraphs()",
        "action; the count is a by-product",
    ),
    (
        "src/core.h",
        "Q_INVOKABLE int clearItems()",
        "action; the count is a by-product",
    ),
    (
        "src/misuse.h",
        "MisuseHandler setMisuseHandler(MisuseHandler handler)",
        "a setter that hands back the handler it replaced; dropping it is the normal use",
    ),
    (
        "src/handle-ops.h",
        "template <typename H, typename T> H makeHandle(T* object)",
        "a creator: hands back the handle it made",
    ),
    (
        "src/handle-ops.h",
        "template <typename H, typename T> H makeHandle(const QCPHandle<T>& source)",
        "a creator: hands back the handle it made",
    ),
)

SKIPPED_MACROS = re.compile(
    r"\b(?:Q_OBJECT|Q_GADGET|Q_PROPERTY|Q_ENUM_NS|Q_ENUM|Q_DISABLE_COPY_MOVE"
    r"|Q_DECLARE_OPERATORS_FOR_FLAGS|Q_DECLARE_TYPEINFO|Q_SLOT|Q_SIGNAL|QCP_LIB_DECL)\b"
    r"(?:\s*\((?:[^()]|\([^()]*\))*\))?"
)
# Comments, string and character literals, and preprocessor lines: blanked, newlines kept so that line
# numbers still match the file.
BLANKED = re.compile(
    r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'|^[ \t]*#[^\n]*",
    re.S | re.M,
)
# A brace or a statement end ends a statement. A single colon ends one too, but only when it reads as
# an access specifier: a constructor's initialiser list keeps its colon.
BOUNDARY = re.compile(r"[;{}]|(?<!:):(?!:)")
ACCESS = re.compile(r"(?:(public|private|protected)\s*)?(?:(slots|signals|Q_SLOTS|Q_SIGNALS)\s*)?")
CLASS_HEAD = re.compile(r"\b(?:class|struct|union)\s+([A-Za-z_]\w*)[^;(){}=]*$")
NAMESPACE_HEAD = re.compile(r"\bnamespace\b\s*(\w*)\s*$")
FUNCTION_HEAD = re.compile(
    r"\)\s*(?:(?:const|noexcept|override|final|volatile|mutable|&&?)\s*|->[^{}]*)*$"
    r"|\b(?:else|try|do)\s*$"
)
SPECIFIERS = re.compile(
    r"\b(?:static|virtual|inline|constexpr|consteval|explicit|Q_INVOKABLE|mutable)\b\s*"
)
ATTRIBUTE = re.compile(r"\[\[[^\]]*\]\]\s*")
# A fluent ops object chains setters; it is a setter whether or not the member is const.
FLUENT_OPS = re.compile(r"Ops(?:Ret)?\b|Ops<")
# A handle or the enclosing class is a creator or chainable setter only when the member changes state.
CREATOR_OR_SELF = re.compile(r"QCPHandle|HandleFor|\bSelf\b|\bRet\b")

SELF_TEST = (
    ("class A {\npublic:\n  int size() const;\n};", 1),
    ("class A {\npublic:\n  [[nodiscard]] int size() const;\n};", 0),
    ("class A {\npublic:\n  A(int n);\n  ~A();\n  void set(int n);\n  A& setX(int x);\n};", 0),
    ("class A {\nprivate:\n  int size() const;\n};", 0),
    ("class A {\npublic:\n  int f() { int x(3); return x; }\n};", 1),
    ("namespace {\nint g();\n}", 0),
    ("class A {\npublic:\n  void f(int a = {}, int b = 2);\n  bool g() const;\n};", 1),
    ("class A {\npublic:\n  Q_OBJECT\n  Q_PROPERTY(int size READ size)\n  int size() const;\n};", 1),
    ("class A {\npublic:\n  // int hidden() const;\n  int shown(const char* s = \"x;y\") const;\n};", 1),
    ("class A : public B {\npublic:\n  Ops<A> at(int i);\n  QCPHandle<A> make();\n};", 0),
    ("class A {\npublic:\n  QCPHandle<A> get() const;\n};", 1),
    ("class A {\npublic:\n  QList<QCPHandle<A>> owned() const;\n};", 1),
    ("class A {\npublic:\n  const A& self() const;\n};", 1),
    ("class A {\npublic signals:\n  int sig();\n};", 1),
    ("class A {\npublic:\n  A() : mA(1), mB{2} {}\n};", 0),
    ("size_t qHash(const A& a, size_t seed = 0) = delete;", 0),
)


@dataclass
class Scope:
    kind: str  # "namespace", "class", or "hidden" (a body the check does not read into)
    name: str = ""
    access: str = "public"


def blank_out(match):
    return re.sub(r"[^\n]", " ", match.group())


def without_noise(text):
    """Same length and line breaks as the input, so an offset here is an offset in the file."""
    text = BLANKED.sub(blank_out, text)
    return SKIPPED_MACROS.sub(blank_out, text)


def open_scope(head):
    if re.search(r"\benum\b", head):
        return Scope("hidden")
    cls = CLASS_HEAD.search(head)
    if cls:
        return Scope("class", cls.group(1))
    namespace = NAMESPACE_HEAD.search(head)
    if namespace:
        return Scope("namespace", namespace.group(1)) if namespace.group(1) else Scope("hidden")
    return Scope("hidden")


def is_public_scope(stack):
    return all(
        scope.kind == "namespace" or (scope.kind == "class" and scope.access == "public")
        for scope in stack
    )


def access_of(text):
    """The access a specifier sets, or None when the text before a colon is not a specifier."""
    spec = text.strip()
    found = ACCESS.fullmatch(spec) if spec else None
    if not found or not (found.group(1) or found.group(2)):
        return None
    return "private" if found.group(1) in ("private", "protected") else "public"


def declarations(text):
    """Yield (offset, statement, enclosing class name) for each statement at class or namespace scope."""
    stack = []
    pending, pending_at, cursor = "", 0, 0
    for found in BOUNDARY.finditer(text):
        chunk = text[cursor : found.start()]
        if not pending.strip():
            pending_at = cursor + len(chunk) - len(chunk.lstrip())
        cursor = found.end()
        token = found.group()
        pending += chunk
        inside_parens = pending.count("(") > pending.count(")")
        if inside_parens:
            pending += token
            continue
        if token == ":":
            access = access_of(pending)
            if access and stack and stack[-1].kind == "class":
                stack[-1].access = access
                pending = ""
            else:
                pending += token
            continue
        if token == "{":
            scope = open_scope(pending)
            if scope.kind == "hidden" and pending.strip() and is_public_scope(stack):
                if FUNCTION_HEAD.search(pending.rstrip()):
                    yield pending_at, pending, _class_name(stack)
            stack.append(scope)
        elif token == "}":
            if stack:
                stack.pop()
        elif is_public_scope(stack) and pending.strip():
            yield pending_at, pending, _class_name(stack)
        pending = ""


def _class_name(stack):
    classes = [scope.name for scope in stack if scope.kind == "class"]
    return classes[-1] if classes else ""


def parse(statement, class_name):
    """Return (return type, name, has [[nodiscard]], is const) for a function declaration, else None."""
    text = " ".join(statement.split())
    if "(" not in text:
        return None
    prefix = text[: text.index("(")]
    if re.search(r"\b(?:operator|using|typedef|friend)\b|=", prefix) or text.endswith("= delete"):
        return None
    nodiscard = "[[nodiscard]]" in text
    prefix = ATTRIBUTE.sub("", prefix)
    prefix = SPECIFIERS.sub("", prefix)
    prefix = re.sub(r"^\s*template\s*<.*?>\s*(?=\S)", "", prefix)
    name = re.search(r"(~?\w+)\s*$", prefix)
    if not name:
        return None
    return_type = prefix[: name.start()].strip()
    if re.search(r"::$|[):]", return_type):
        return None
    is_const = re.search(r"\)\s*const\b", text) is not None
    return return_type, name.group(1), nodiscard, is_const


def is_exempt(return_type, name, class_name, is_const):
    if not return_type or name.startswith("~") or return_type == "void":
        return True
    if FLUENT_OPS.search(return_type):
        return True
    if is_const:
        return False  # a const member answers a query, even when it returns a handle
    if CREATOR_OR_SELF.search(return_type):
        return True
    return re.sub(r"[&*\s]|const", "", return_type) == class_name


def gaps_in(text):
    for offset, statement, class_name in declarations(text):
        parsed = parse(statement, class_name)
        if not parsed:
            continue
        return_type, name, nodiscard, is_const = parsed
        if nodiscard or is_exempt(return_type, name, class_name, is_const):
            continue
        yield offset, " ".join(statement.split())


def gap_lines(root):
    headers = sorted((Path(root) / "src").rglob("*.h"))
    allowed = {(file, decl) for file, decl, _reason in EXCEPTIONS}
    for header in headers:
        relative = header.relative_to(root).as_posix()
        text = without_noise(header.read_text(encoding="utf-8"))
        for offset, decl in gaps_in(text):
            if (relative, decl) not in allowed:
                line = text.count("\n", 0, offset) + 1
                yield f"{relative}:{line}: {decl}"


def self_test_failures():
    for snippet, expected in SELF_TEST:
        found = len(list(gaps_in(without_noise(snippet))))
        if found != expected:
            yield f"self-test: expected {expected} gap(s), found {found}: {snippet!r}"


def main(argv):
    failures = list(self_test_failures())
    print("\n".join(failures))
    root = Path(argv[1] if len(argv) > 1 else ".")
    gaps = list(gap_lines(root))
    print("\n".join(gaps))
    print(f"{len(gaps)} public value-returning declaration(s) without [[nodiscard]] in src")
    return 1 if gaps or failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
