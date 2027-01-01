// The page around the live plot: the list, the search and the code. The plot itself is the C++ program
// (gallery.cpp), which offers showPlot(name), resetView() and setDark(on).
const $ = id => document.getElementById(id);
const plots = new Map();   // name -> plot, with its card
let live = null;           // the running program, once loaded
let shown = null;

function make(tag, properties = {}, ...children) {
  const element = Object.assign(document.createElement(tag), properties);
  element.append(...children);
  return element;
}

function card(plot) {
  const image = make('img', { src: `images/${plot.image}`, alt: '', loading: 'lazy' });
  plot.card = make('button', { className: 'card', onclick: () => visit(plot.name) }, image, plot.title);
  plot.searched = `${plot.title} ${plot.name} ${plot.text} ${plot.code}`.toLowerCase();
  plots.set(plot.name, plot);
  return plot.card;
}

function fillList(groups) {
  let inShowcase = true;
  for (const group of groups) {
    if (inShowcase && !group.showcase)
      $('list').append(make('p', { className: 'from-guide', textContent: 'Every example of the guide' }));
    inShowcase = group.showcase;
    group.box = make('details', { open: group.showcase },
      make('summary', {}, `${group.title} `, make('small', { textContent: group.plots.length })),
      make('div', { className: 'cards' }, ...group.plots.map(card)));
    $('list').append(group.box);
  }
}

function search(groups) {
  const words = $('search').value.toLowerCase().split(/\s+/).filter(Boolean);
  for (const group of groups) {
    for (const plot of group.plots)
      plot.card.hidden = !words.every(word => plot.searched.includes(word));
    group.box.hidden = group.plots.every(plot => plot.card.hidden);
    group.box.open = words.length > 0 || group.showcase || group.plots.some(plot => plot.name === shown);
  }
  document.querySelector('.from-guide').hidden = groups.every(group => group.showcase || group.box.hidden);
  $('nothing').hidden = groups.some(group => !group.box.hidden);
}

const CODE = new RegExp([
  String.raw`(?<comment>\/\/.*)`, String.raw`(?<string>"(?:\\.|[^"\\])*")`,
  String.raw`(?<keyword>\b(?:auto|const|double|float|int|bool|for|if|else|return|struct|using|namespace|static|true|false)\b)`
].join('|'), 'g');

function coloured(code) {
  const parts = [];
  let end = 0;
  for (const match of code.matchAll(CODE)) {
    const kind = Object.keys(match.groups).find(name => match.groups[name] !== undefined);
    parts.push(code.slice(end, match.index), make('span', { className: kind, textContent: match[0] }));
    end = match.index + match[0].length;
  }
  return [...parts, code.slice(end)];
}

function show(name) {
  const plot = plots.get(name) ?? plots.values().next().value;
  plots.get(shown)?.card.removeAttribute('aria-current');
  shown = plot.name;
  plot.card.setAttribute('aria-current', 'true');
  plot.card.closest('details').open = true;
  plot.card.scrollIntoView({ block: 'nearest' });
  document.title = `${plot.title} · NeoQCP gallery`;
  $('title').textContent = plot.title;
  $('text').textContent = plot.text;
  $('guide').href = plot.guide;
  $('code').replaceChildren(...coloured(plot.code));
  $('preview').src = `images/${plot.image}`;
  $('preview').alt = plot.title;
  live?.showPlot(plot.name);
}

function visit(name) {
  if (name !== shown)
    history.pushState(null, '', `?plot=${name}`);
  show(name);
  openMenu(false);
}

function openMenu(open) {
  $('sidebar').classList.toggle('open', open);
  $('menu').setAttribute('aria-expanded', open);
}

function setDark(dark) {
  document.documentElement.dataset.theme = dark ? 'dark' : 'light';
  $('theme').setAttribute('aria-pressed', dark);
  live?.setDark(dark);
}

const isDark = () => document.documentElement.dataset.theme === 'dark';
const requested = () => new URLSearchParams(location.search).get('plot');

function connect(groups) {
  $('search').oninput = () => search(groups);
  $('menu').onclick = () => openMenu(!$('sidebar').classList.contains('open'));
  $('theme').onclick = () => { setDark(!isDark()); localStorage.setItem('dark', isDark()); };
  $('reset').onclick = () => live.resetView();
  $('show-code').onclick = () => {
    $('code-panel').hidden = !$('code-panel').hidden;
    $('show-code').setAttribute('aria-expanded', !$('code-panel').hidden);
  };
  $('copy').onclick = async () => {
    await navigator.clipboard.writeText(plots.get(shown).code);
    $('copy').textContent = 'Copied';
    setTimeout(() => { $('copy').textContent = 'Copy'; }, 1500);
  };
  addEventListener('popstate', () => show(requested()));
  addEventListener('keydown', event => {
    if (event.key === 'Escape')
      openMenu(false);
    if (event.key !== '/' || event.target === $('search'))
      return;
    event.preventDefault();
    openMenu(true);
    $('search').focus();
  });
}

async function startPlots() {
  const stopped = why => {
    live = null;
    $('reset').disabled = true;
    $('preview').hidden = $('status').hidden = false;
    $('status').textContent = `The live plot stopped (${why}). Reload the page to start it again.`;
  };
  try {
    const program = await qtLoad({
      qt: {
        onExit: exit => stopped(exit.text ?? exit.code),
        entryFunction: window.neoqcp_gallery_entry,
        containerElements: [$('screen')],
      },
    });
    live = program;
    live.setDark(isDark());
    live.showPlot(shown);
    $('reset').disabled = false;
    $('preview').hidden = $('status').hidden = true;
  } catch (error) {
    console.error(error);
    $('status').textContent = `The live plot could not start: ${error}`;
  }
}

async function start() {
  const stored = localStorage.getItem('dark');
  setDark(stored === null ? matchMedia('(prefers-color-scheme: dark)').matches : stored === 'true');
  const groups = await (await fetch('catalogue.json')).json();
  fillList(groups);
  connect(groups);
  show(requested());
  await startPlots();
}
start();
