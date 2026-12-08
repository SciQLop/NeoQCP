#!/bin/env python3
# taken from https://github.com/radareorg/cutter/blob/master/src/bindings/src_list.py

import os
import sys
import xml.etree.ElementTree as Et
import re
import argparse

only_xml = re.compile("( *<.*\n?.*>)")

parser = argparse.ArgumentParser(description='PySide/shiboken generated file list predictor')
parser.add_argument('--build-system', default='meson')
parser.add_argument('--bindings')
# --headers lists the .h files shiboken writes next to the .cpp files, so meson orders them before the compiles.
parser.add_argument('--headers', action='store_true')
args = parser.parse_args()

bindings = args.bindings
build_system = args.build_system


def fix_name(name):
    # shiboken turns '::' (and template brackets) into '_' in wrapper file names
    return name.replace('::','_').replace('<','_').replace('>','_')

def find_all_objects(node, found=None):
    found = found or []
    found += list(map(lambda t:fix_name(t.attrib['name']), filter(lambda n: n.get('generate','yes') == 'yes' , node.findall('object-type')+node.findall('value-type')+node.findall('interface-type'))))
    # Only smart pointers with explicit instantiations get a wrapper file; without that
    # attribute split(',') yields one empty name and a phantom output.
    smart_ptrs = node.findall('smart-pointer-type')
    for sp in smart_ptrs:
        classes = [c for c in sp.attrib.get('instantiations', '').split(',') if c.strip()]
        for c in classes:
            c = c.split('=')[0].strip()
            found.append(f"{sp.attrib['name']}_{c}")
    for item in node.findall('namespace-type'):
        if item.attrib.get('visible', 'true') in ['true', 'auto']:
            found += [item.attrib['name']]
        found += list(map(lambda name:f"{item.attrib['name']}_{name}",find_all_objects(item)))
    return found


def get_cpp_files_gen(include_package=True):
    with open(bindings,'r') as f:
        # Strip comments first: the scrub below keeps only tag lines, and a comment
        # containing angle brackets (e.g. "HandleFor<T>") would be truncated at its
        # first '>' and left unterminated, which breaks the XML parse.
        text = re.sub('<!--.*?-->', '', f.read(), flags=re.DOTALL)
        clean = '\n'.join(only_xml.findall(text))
        xml=Et.fromstring(clean)
        types = find_all_objects(xml)
        package = xml.attrib['package']

    cpp_files_gen = [f"{package.lower()}_module_wrapper.cpp"]+[f"{typename.lower()}_wrapper.cpp" for typename in types]

    if include_package:
        cpp_files_gen = [os.path.join(package, f) for f in cpp_files_gen]

    return cpp_files_gen


def cmd_cmake():
    sys.stdout.write(";".join(get_cpp_files_gen()))


def cmd_qmake():
    sys.stdout.write("\n".join(get_cpp_files_gen()) + "\n")


def header_name(cpp_name):
    if cpp_name.endswith('_module_wrapper.cpp'):
        return cpp_name[:-len('_module_wrapper.cpp')] + '_python.h'
    return cpp_name[:-len('.cpp')] + '.h'


def cmd_meson():
    cpp_files = get_cpp_files_gen(include_package=False)
    names = [header_name(f) for f in cpp_files] if args.headers else cpp_files
    sys.stdout.write(";".join(names))


cmds = {"cmake": cmd_cmake, "qmake": cmd_qmake, "meson": cmd_meson}

cmds[build_system]()
