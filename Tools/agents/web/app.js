{
const { html, render, useState, useEffect, useRef, useMemo } = window.htmPreact;
const TOKEN = document.querySelector('meta[name=hub-token]').content;
const AI = { claude: 'Claude', codex: 'ChatGPT Codex', gemini: 'Gemini' };
const ACCESS = { read: 'Read only', edit: 'Can edit files', run: 'Can edit and run commands' };
const AGENT = { working: ['run', 'Working'], stalled: ['wait', 'Quiet 5+ min'], waiting: ['wait', 'Needs you'], finished: ['ok', 'Finished'], failed: ['bad', 'Failed'], stopped: ['off', 'Stopped'], done: ['ok', 'Done'] };
const PIPE = { running: ['run', 'Running'], waiting: ['wait', 'Waiting'], passed: ['ok', 'Passed'], failed: ['bad', 'Failed'], canceled: ['off', 'Canceled'], skipped: ['off', 'Skipped'] };

// ---- server
async function api(path, body) {
  const r = await fetch('/api/' + path, body ? { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-Hub-Token': TOKEN }, body: JSON.stringify(body) } : {});
  const d = await r.json();
  if (!r.ok) throw Error(d.error || 'Something went wrong.');
  return d;
}
let toast = () => {}, refresh = () => {};
const go = path => { location.hash = '#/' + path; };
async function act(work) { try { const r = await work(); await refresh(); return r; } catch (e) { toast(e.message); } }
// Runs work now and again after each pause, until the component goes away or deps change.
function usePoll(work, pause, deps) {
  useEffect(() => {
    let live = true, timer;
    const tick = async () => { await work(() => live).catch(e => live && toast(e.message)); if (live && pause) timer = setTimeout(tick, document.hidden ? pause * 4 : pause); };
    tick();
    return () => { live = false; clearTimeout(timer); };
  }, deps);
}

// ---- words
let NOW = 0;
const span = s => s < 60 ? Math.max(0, Math.round(s)) + 's' : s < 3600 ? Math.floor(s / 60) + 'm ' + Math.floor(s % 60) + 's' : Math.floor(s / 3600) + 'h ' + Math.floor(s % 3600 / 60) + 'm';
const ago = t => { const s = NOW - t; return s < 60 ? 'just now' : s < 3600 ? Math.floor(s / 60) + ' min ago' : s < 86400 ? Math.floor(s / 3600) + ' h ago' : Math.floor(s / 86400) + ' d ago'; };
const many = (n, word) => `${n} ${word}${n === 1 ? '' : 's'}`;
const plain = t => t.replace(/^STEP (\w+):/gm, '$1:').replace(/\*\*|`|^#+ /gm, '');
const nameOf = (S, folder) => S.project.worktrees.find(w => w.path === folder)?.name || folder.split(/[\\/]/).pop();
// Agent text is only ever rendered as text, never as HTML.
const STEP = /^\W*STEP (added|improved|fixed|tested|researched)\s*:\s*(.+?)\W*$/gim;
const rich = text => text.replace(STEP, (_, k, t) => `**${k[0].toUpperCase() + k.slice(1).toLowerCase()}:** ${t}`).split(/```[^\n]*\n?([\s\S]*?)```/).map((part, i) => i % 2 ? html`<pre>${part.trimEnd()}</pre>` :
  part.split(/(`[^`\n]+`|\*\*[^*\n]+\*\*)/).map(x => /^`.+`$/.test(x) ? html`<code>${x.slice(1, -1)}</code>` : /^\*\*.+\*\*$/.test(x) ? html`<b>${x.slice(2, -2).replaceAll('`', '')}</b>` : x));

// Reviews and manager reports are only read, so once finished they need nothing from you.
const shownState = a => a.role !== 'worker' && a.state === 'waiting' ? 'finished' : a.state;

// ---- small parts
const PATHS = {
  ok: 'M4 8.5l2.7 2.7L12 5.5', bad: 'M5 5l6 6M11 5l-6 6', off: 'M4.5 8h7', wait: 'M8 2.5a5.5 5.5 0 1 0 0 11 5.5 5.5 0 0 0 0-11zM8 5v3l2 1.5', alert: 'M8 2.5L14 13H2zM8 6.5v3M8 11.3v.1', run: 'M8 3a5 5 0 1 1-5 5',
  map: 'M2.5 3h4v3.5h-4zM9.5 9.5h4V13h-4zM6.5 5H9c2 0 2.5 1 2.5 4.5', agents: 'M3 4h10v7H8l-3 2.5V11H3z', pipelines: 'M3.5 8h2m5 0h2M5.5 8a2.5 2.5 0 1 0 5 0 2.5 2.5 0 1 0-5 0', branches: 'M5 3v10M5 9c4 0 6-1 6-4M11 5V3', manager: 'M3 13V9m3.5 4V5M10 13V7m3 6V3', skills: 'M4 3h6.5L12 4.5V13H4zM6 7h4M6 10h4', team: 'M6 7.5A2 2 0 1 0 6 3.5a2 2 0 0 0 0 4zM2.5 13c0-4 7-4 7 0M11 7.5a1.6 1.6 0 1 0 0-3M11.5 9.6c1.3.4 2 1.6 2 3.4' };
const Icon = ({ name, size = 16 }) => html`<svg width=${size} height=${size} viewBox="0 0 16 16" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path class=${name === 'run' ? 'spin' : ''} d=${PATHS[name]} /></svg>`;
const Pill = ({ of, map }) => { const [tone, word] = map[of] || ['off', of]; return html`<span class="pill ${tone}"><${Icon} name=${tone} />${word}</span>`; };
const Dot = ({ tone, title }) => html`<span class="dot ${tone}" title=${title} role="img" aria-label=${title}><${Icon} name=${tone} size=${15} /></span>`;
const Empty = ({ title, children }) => html`<div class="list empty"><h2>${title}</h2>${children}</div>`;
const Button = ({ run, tone = '', children, ...rest }) => { const [busy, set] = useState(false); const live = useRef(true); useEffect(() => () => { live.current = false; }, []);
  return html`<button type="button" class="btn ${tone}" disabled=${busy} onClick=${async () => { set(true); await act(run); if (live.current) set(false); }} ...${rest}>${children}</button>`; };
function Dialog({ title, close, children }) { const ref = useRef(); useEffect(() => { ref.current.showModal(); }, []);
  return html`<dialog ref=${ref} aria-label=${title} onClose=${close} onClick=${e => e.target === ref.current && ref.current.close()}><div class="form"><h1>${title}</h1>${children}</div></dialog>`; }

// A stage is as healthy as its worst job.
const stageState = jobs => ['running', 'failed', 'waiting', 'canceled', 'passed', 'skipped'].find(s => jobs.some(j => j.state === s));
const Mini = ({ p }) => html`<span class="mini">${p.stages.map(s => { const st = stageState(p.jobs.filter(j => j.stage === s)); return html`<${Dot} tone=${PIPE[st][0]} title=${s + ': ' + PIPE[st][1]} />`; })}</span>`;
const took = p => { const a = p.jobs.filter(j => j.started); if (!a.length) return ''; const live = ['running', 'waiting'].includes(p.state); return span((live ? NOW : Math.max(...a.map(j => j.ended || j.started))) - Math.min(...a.map(j => j.started))); };

// An agent's work moves through the same four steps every time.
function steps(a) {
  const checks = a.checks && !a.checks.old, review = a.review && !a.review.old;
  const tone = s => ({ working: 'run', running: 'run', stalled: 'wait', waiting: 'wait', passed: 'ok', failed: 'bad', unclear: 'wait' })[s] || 'off';
  return [
    { name: 'Work', tone: { working: 'run', stalled: 'wait', failed: 'bad', stopped: 'off' }[a.state] || 'ok', text: { working: 'In progress', stalled: 'Quiet for a while', failed: 'Failed', stopped: 'Stopped' }[a.state] || 'Finished' },
    { name: 'Checks', tone: checks ? tone(a.checks.state) : 'off', text: !a.checks ? 'Not run' : checks ? PIPE[a.checks.state][1] : 'Out of date', href: a.checks && '#/pipelines/' + a.checks.id },
    { name: 'Review', tone: review ? tone(a.review.state) : 'off', text: !a.review ? 'Not asked' : !review ? 'Out of date' : { passed: 'Approved', failed: 'Needs work', working: 'Reviewing', stalled: 'Reviewing', unclear: 'No clear verdict', stopped: 'Stopped' }[a.review.state] || a.review.state, href: a.review && '#/agents/' + a.review.id },
    { name: 'Your sign-off', tone: a.state === 'done' ? 'ok' : 'off', text: a.state === 'done' ? 'Done' : 'Waiting for you' }];
}

// ---- agents
const sessionState = e => e.active ? 'working' : e.waiting ? 'waiting' : 'idle';
const SESSION = { working: ['run', 'Working'], waiting: ['wait', 'Your turn'], idle: ['off', 'Idle'] };
const SessionRow = ({ S, e }) => { const live = e.helpers.filter(h => h.active); return html`<a class="item agent" href="#/sessions/${e.id}">
  <div class="main"><div class="title">${e.title}</div><div class="line dim">${plain(e.last || 'No reply yet').split('\n')[0]}</div><div class="small dim">${AI[e.provider]} in your terminal, ${nameOf(S, e.folder)}, ${ago(e.changed)}</div>
    ${live.length > 0 && html`<div class="helpers">${live.slice(0, 6).map(h => html`<span class="fchip">${h.title}</span>`)}</div>`}</div>
  <span class="small dim">${e.helpers.length ? live.length ? many(live.length, 'helper') + ' working' : many(e.helpers.length, 'helper') : ''}</span><span class="right"><${Pill} of=${sessionState(e)} map=${SESSION} /></span></a>`; };

function Session({ S, id }) {
  const parent = S.external.find(e => e.id === id || e.helpers.some(h => h.id === id)), helper = parent?.id !== id && parent?.helpers.find(h => h.id === id), e = helper || parent, [tab, setTab] = useState('map');
  if (!e) return html`<div class="page"><${Empty} title="This session is no longer listed"><p>Sessions are listed for a day after they were last used.</p><a class="btn" href="#/agents">Back to agents</a><//></div>`;
  const tests = S.pipelines.filter(p => p.folder === e.folder && !p.agent);
  return html`<div class="page wide"><div class="head"><div class="grow"><div class="crumb"><a href="#/agents">Agents</a>${helper && html` / <a href="#/sessions/${parent.id}">${parent.title}</a>`}</div><h1 class="wrapany">${e.title}</h1><p class="dim">${AI[e.provider]}${helper ? ' helper' : ' in your terminal'}, ${nameOf(S, e.folder)}, last active ${ago(e.changed)}. Reply in the terminal.</p></div><${Pill} of=${helper ? e.active ? 'working' : 'idle' : sessionState(e)} map=${helper ? { ...SESSION, idle: ['ok', 'Finished'] } : SESSION} /></div>
    <div class="tabs" role="tablist">${[['map', 'Work map'], ['last', 'Latest message'], ...(helper ? [] : [['helpers', `Helpers ${e.helpers.length || ''}`], ['tests', `Pipelines ${tests.length || ''}`]])].map(([k, w]) => html`<button role="tab" aria-selected=${tab === k} onClick=${() => setTab(k)}>${w}</button>`)}</div>
    ${tab === 'map' && html`<${WorkMap} source=${'session-' + id} key=${id} />`}${tab === 'last' && html`<div class="msg">${rich(e.last || 'Nothing yet.')}</div>`}
    ${tab === 'helpers' && (e.helpers.length ? html`<div class="list">${e.helpers.map(h => html`<a class="item agent" href="#/sessions/${h.id}" key=${h.id}><div class="main"><div class="title">${h.title}</div><div class="line dim">${plain(h.last || 'Working').split('\n')[0]}</div></div><span class="small dim">${ago(h.changed)}</span><span class="right"><${Pill} of=${h.active ? 'working' : 'idle'} map=${{ ...SESSION, idle: ['ok', 'Finished'] }} /></span></a>`)}</div>` : html`<${Empty} title="This session has not used helpers today" />`)}
    ${tab === 'tests' && (tests.length ? html`<${PipeList} S=${S} items=${tests} />` : html`<${Empty} title="No tests have run in this folder lately" />`)}</div>`;
}
function Agents({ S }) {
  const [making, make] = useState(false), [old, showOld] = useState(false);
  const site = S.agents.filter(a => a.role !== 'manager').map(a => ({ key: a.id, at: a.ended || a.started, state: a.state === 'done' || shownState(a) === 'finished' ? 'old' : ['working', 'stalled'].includes(a.state) ? 'live' : 'you', row: html`<a class="item agent" key=${a.id} href="#/agents/${a.id}">
        <div class="main"><div class="title">${a.title}</div><div class="line dim">${a.error || plain(a.last ? (a.last.kind === 'tool' ? a.last.name + ': ' : '') + a.last.text : 'Starting')}</div>
          <div class="small dim">${AI[a.provider]}, started here, ${nameOf(S, a.folder)}, ${ago(a.ended || a.started)}${a.editor ? ', has the Unreal editor' : ''}${a.queued ? ', ' + many(a.queued, 'message') + ' queued' : ''}</div></div>
        ${a.role === 'worker' ? html`<span class="mini">${steps(a).map(s => html`<${Dot} tone=${s.tone} title=${s.name + ': ' + s.text} />`)}</span>` : html`<span />`}
        <span class="right"><${Pill} of=${shownState(a)} map=${AGENT} /></span></a>` }));
  const all = [...site, ...S.external.map(e => ({ key: e.id, at: e.changed, state: { working: 'live', waiting: 'you', idle: 'old' }[sessionState(e)], row: html`<${SessionRow} S=${S} e=${e} key=${e.id} />` }))].sort((a, b) => b.at - a.at);
  const part = (state, title) => { const rows = all.filter(x => x.state === state), shown = state === 'old' && !old ? rows.slice(0, 5) : rows; return rows.length > 0 && html`<section class="part"><h2>${title} <span class="count">${rows.length}</span></h2><div class="list">${shown.map(x => x.row)}</div>${shown.length < rows.length && html`<button class="btn" onClick=${() => showOld(true)}>Show ${rows.length - shown.length} more</button>`}</section>`; };
  return html`<div class="page"><div class="head"><div class="grow"><h1>Agents</h1><p class="dim">Everything Claude, Codex and Gemini are doing in this project, here and in your terminals.</p></div><button class="btn main" onClick=${() => make(true)}>New agent</button></div>
    ${part('live', 'Working now') || html`<p class="dim">Nothing is working right now.</p>`}${part('you', 'Waiting for you')}${part('old', 'Earlier')}
    ${making && html`<${NewAgent} S=${S} close=${() => make(false)} />`}</div>`;
}

function NewAgent({ S, close }) {
  const [f, set] = useState({ title: '', task: '', provider: Object.keys(AI).find(p => S.providers[p]) || 'claude', model: '', access: 'edit', folder: 'new', owns: '', editor: false, checks: 'quick', skills: [] });
  const [skills, setSkills] = useState([]), [error, fail] = useState(''), [busy, setBusy] = useState(false);
  useEffect(() => { api('skills').then(setSkills, e => fail(e.message)); }, []);
  const on = k => e => set({ ...f, [k]: e.target.type === 'checkbox' ? e.target.checked : e.target.value, ...(k === 'provider' ? { model: '' } : {}) });
  const hint = [f.provider === 'codex' && f.access === 'edit' && 'Codex can also run commands inside its sandbox.', f.provider !== 'codex' && f.access === 'edit' && 'It cannot build or run most commands.', f.provider === 'gemini' && f.access === 'read' && 'Gemini uses its slower plan mode for this.',
    f.folder === 'new' && 'A new folder starts from your last commit, without uncommitted changes.', f.folder === 'main' && f.access !== 'read' && 'It will edit the same files you have open.'].filter(Boolean).join(' ');
  const submit = async e => { e.preventDefault(); setBusy(true); try { const r = await api('create', f); await refresh(); close(); go('agents/' + r.id); } catch (x) { fail(x.message); setBusy(false); } };
  return html`<${Dialog} title="New agent" close=${close}><form class="form" style="padding:0" onSubmit=${submit}>
    <label class="field"><span>Name</span><input id="n-title" required maxlength="80" value=${f.title} onInput=${on('title')} placeholder="Puddle Boots relic" autocomplete="off" /></label>
    <label class="field"><span>Task</span><textarea id="n-task" required rows="5" value=${f.task} onInput=${on('task')} placeholder="What to do, and how you will know it is done" /></label>
    <div class="two">
      <label class="field"><span>AI</span><select id="n-ai" value=${f.provider} onChange=${on('provider')}>${Object.entries(AI).map(([k, w]) => html`<option value=${k} disabled=${!S.providers[k]}>${w}${S.providers[k] ? '' : ' (not installed)'}</option>`)}</select></label>
      <label class="field"><span>Model</span><input value=${f.model} onInput=${on('model')} placeholder="Default" autocomplete="off" /></label>
      <label class="field"><span>Access</span><select id="n-access" value=${f.access} onChange=${on('access')}>${Object.entries(ACCESS).map(([k, w]) => html`<option value=${k}>${w}</option>`)}</select></label>
      <label class="field"><span>Where it works</span><select id="n-folder" value=${f.folder} onChange=${on('folder')}><option value="new">New folder and branch (safest)</option><option value="main">Main folder</option>${S.project.worktrees.filter(w => w.name !== 'main folder').map(w => html`<option value=${w.path}>${w.name}</option>`)}</select></label></div>
    <p class="dim small">${hint}</p>
    ${f.access !== 'read' && html`<div class="two"><label class="field"><span>Files it owns</span><input value=${f.owns} onInput=${on('owns')} placeholder="Source/Duck/Relics, Config/Balance" autocomplete="off" /><small>No other agent can claim these.</small></label>
      <label class="field"><span>When it finishes</span><select id="n-checks" value=${f.checks} onChange=${on('checks')}><option value="">Do nothing</option>${S.config.presets.map(p => html`<option value=${p.id}>Run: ${p.name}</option>`)}</select><small>Runs as a pipeline on its changes.</small></label></div>`}
    <label class="check"><input type="checkbox" checked=${f.editor} onChange=${on('editor')} /><span>May use the Unreal editor and builds<small>Only one agent at a time.</small></span></label>
    ${skills.length > 0 && html`<div class="field"><span>Skills</span><div class="two" style="gap:6px 16px">${skills.map(s => html`<label class="check" title=${s.description}><input type="checkbox" checked=${f.skills.includes(s.name)} onChange=${e => set({ ...f, skills: e.target.checked ? [...f.skills, s.name] : f.skills.filter(n => n !== s.name) })} />${s.name}</label>`)}</div></div>`}
    ${error && html`<p class="msg error" role="alert">${error}</p>`}
    <div class="end"><button type="button" class="btn" onClick=${close}>Cancel</button><button class="btn main" id="n-go" disabled=${busy}>Start agent</button></div></form><//>`;
}

// Tool calls in a row fold into one line so the conversation stays readable.
function grouped(events) { const out = []; for (const e of events) { const last = out.at(-1); if (e.kind === 'tool' && last?.tools) last.tools.push(e); else out.push(e.kind === 'tool' ? { tools: [e] } : e); } return out; }

function Agent({ S, id }) {
  const [a, set] = useState(null), [tab, setTab] = useState('chat'), [text, setText] = useState(''), [running, run] = useState(false), end = useRef(), seen = useRef('');
  const brief = S.agents.find(x => x.id === id);
  const load = async (live = () => true) => { const d = await api('agent?id=' + encodeURIComponent(id)); if (live()) set(d); };
  usePoll(load, 1500, [id]);
  const key = a && [a.version, a.queue.length, a.state, tab].join();
  useEffect(() => { // follow new output only if the reader is already at the bottom
    const box = document.querySelector('.body'); if (!key || tab !== 'chat' || key === seen.current) return;
    const first = !seen.current; seen.current = key;
    if (first || box.scrollHeight - box.scrollTop - box.clientHeight < 420) box.scrollTop = box.scrollHeight; }, [key]);
  const chat = useMemo(() => a && grouped(a.events).map((e, i) => e.tools ? html`<details class="tools" key=${i}><summary>${many(e.tools.length, 'action')}: ${[...new Set(e.tools.map(t => t.name))].join(', ')}</summary>${e.tools.map(t => html`<div><b>${t.name}</b> ${t.text}</div>`)}</details>` : html`<div class="msg ${e.kind}" key=${i}>${rich(e.text)}</div>`), [a?.version, a?.events.at(-1)?.text.length]);
  if (!brief) return html`<div class="page"><${Empty} title="This agent is not in the list"><a class="btn" href="#/agents">Back to agents</a><//></div>`;
  if (!a) return html`<div class="page dim">Loading</div>`;
  const busy = ['working', 'stalled'].includes(a.state), worker = a.role === 'worker', done = a.state === 'done';
  const mine = S.pipelines.filter(p => p.agent === id);
  const send = async () => { if (!text.trim()) return; const r = await act(async () => { await api('send', { id, text }); return true; }); if (r) { setText(''); await load(); } };
  return html`<div class="page">
    <div class="head"><div class="grow"><div class="crumb"><a href="#/agents">Agents</a> / ${AI[a.provider]}</div><h1 class="wrapany">${a.title}</h1></div><${Pill} of=${shownState(a)} map=${AGENT} />
      ${busy && html`<${Button} tone="danger" run=${async () => { await api('stop', { id }); toast('Stopping. Its file changes are kept.'); }}>Stop<//>`}
      ${!busy && !done && worker && html`<select class="auto" aria-label="Ask another AI to review" value="" onChange=${e => { const provider = e.target.value; e.target.value = ''; if (provider) act(async () => go('agents/' + (await api('review', { id, provider })).id)); }}><option value="">Get a review</option>${Object.keys(AI).filter(p => p !== a.provider && S.providers[p]).map(p => html`<option value=${p}>by ${AI[p]}</option>`)}</select>`}
      ${!busy && !done && a.access !== 'read' && html`<button class="btn" onClick=${() => run(true)}>Run checks</button>`}
      ${!busy && !done && html`<${Button} tone="main" run=${async () => toast((await api('done', { id })).note)}>Mark done<//>`}</div>
    ${worker && html`<div class="flow">${steps(a).map(s => { const inner = html`<${Dot} tone=${s.tone} title="" /><span><b>${s.name}</b><span class="dim small">${s.text}</span></span>`; return s.href ? html`<a href=${s.href}>${inner}</a>` : html`<div>${inner}</div>`; })}</div>`}
    ${a.denied.length > 0 && html`<div class="note in"><${Icon} name="alert" /><span>It was not allowed to use ${[...new Set(a.denied)].join(', ')}. Start a new agent with more access if it needs that.</span></div>`}
    <div class="tabs" role="tablist">${[['chat', 'Conversation'], ...(worker ? [['map', 'Map']] : []), ['diff', 'Changes'], ...(worker ? [['pipes', `Pipelines ${mine.length || ''}`]] : [])].map(([k, w]) => html`<button role="tab" aria-selected=${tab === k} onClick=${() => setTab(k)}>${w}</button>`)}</div>
    ${tab === 'map' ? html`<${WorkMap} source=${'agent-' + id} />` : html`<div class="split"><div>
      ${tab === 'chat' && html`<div class="chat">${chat}${a.error && html`<div class="msg error">${a.error}</div>`}${a.queue.map(q => html`<div class="msg user old">Sends when it finishes: ${q}</div>`)}${busy && html`<span><${Pill} of=${a.state} map=${AGENT} /></span>`}<div ref=${end} /></div>
        ${!done && html`<form class="compose" onSubmit=${e => { e.preventDefault(); send(); }}><textarea id="say" rows="2" aria-label="Message this agent" placeholder="Message this agent" value=${text} onInput=${e => setText(e.target.value)} onKeyDown=${e => { if (e.key === 'Enter' && !e.shiftKey && !e.isComposing) { e.preventDefault(); send(); } }} /><button class="btn main">Send</button></form>`}`}
      ${tab === 'diff' && html`<${Changes} id=${id} version=${a.version} />`}
      ${tab === 'pipes' && (mine.length ? html`<${PipeList} S=${S} items=${mine} />` : html`<${Empty} title="No checks have run on this work"><p>Run them once the agent has finished.</p><//>`)}</div>
      <aside class="facts"><dl>${[['Task', a.task], ['AI', AI[a.provider] + (a.model ? ', ' + a.model : '')], ['Access', ACCESS[a.access]], ['Folder', nameOf(S, a.folder)], a.owns.length && ['Owns', a.owns.join(', ')], a.skills.length && ['Skills', a.skills.join(', ')], a.editor && ['Unreal editor', 'Held by this agent'], a.tokens && ['Tokens written', a.tokens.toLocaleString()], ['Started', ago(a.created)]].filter(Boolean).map(([k, v]) => html`<div><dt>${k}</dt><dd>${v.length > 300 ? v.slice(0, 300) + ' …' : v}</dd></div>`)}</dl></aside></div>`}
    ${running && html`<${RunPipeline} S=${S} agent=${a} close=${() => run(false)} />`}</div>`;
}

function Changes({ id, version }) {
  const [c, set] = useState(null);
  usePoll(async live => { const d = await api('changes?id=' + encodeURIComponent(id)); if (live()) set(d); }, 0, [id, version]);
  const files = useMemo(() => c && c.diff.split(/^(?=diff --git )/m).filter(Boolean).map(t => { const lines = t.trimEnd().split('\n'), at = lines.findIndex(l => l.startsWith('@@')); return { name: (t.match(/^\+\+\+ b\/(.+)$/m) || t.match(/^diff --git a\/(.+?) b\//) || [, 'Changes'])[1], lines: at < 0 ? lines.slice(1) : lines.slice(at), add: lines.filter(l => /^\+(?!\+\+ )/.test(l)).length, del: lines.filter(l => /^-(?!-- )/.test(l)).length }; }), [c]);
  if (!c) return html`<p class="dim">Loading changes</p>`;
  if (!files.length) return html`<${Empty} title="No uncommitted changes in this folder" />`;
  return html`<div class="chat"><p class="dim">${many(c.files.length, 'changed file')} in this folder</p>${files.map(f => html`<details class="file" open=${files.length < 8 && f.lines.length < 400}><summary>${f.name} <span class="small" style="color:var(--ok)">+${f.add}</span> <span class="small" style="color:var(--bad)">-${f.del}</span></summary><pre>${f.lines.slice(0, 1500).map(l => html`<span class=${l[0] === '+' ? 'add' : l[0] === '-' ? 'del' : l.startsWith('@@') ? 'hunk' : ''}>${l || ' '}</span>`)}</pre></details>`)}</div>`;
}

// ---- pipelines
const pipeTitle = (S, p, a) => a ? a.title : p.recorded ? 'Tests in ' + nameOf(S, p.folder) : p.subject || 'Checks';
const score = p => `${p.jobs.filter(j => j.state === 'passed').length} of ${p.jobs.length} passed`;
const PipeList = ({ S, items }) => html`<div class="list">${items.map(p => { const a = S.agents.find(x => x.id === p.agent); return html`<a class="item pipe" key=${p.id} href="#/pipelines/${p.id}">
  <span><${Pill} of=${p.state} map=${PIPE} /></span><div class="main"><div class="title">${pipeTitle(S, p, a)}</div><div class="small dim wrapany">${p.recorded ? html`${score(p)}, ${many(p.runs, 'run')}, on ${p.branch || 'no branch'}. ${p.jobs.slice(-4).map(j => j.name).join(', ')}` : html`#${p.id} on ${nameOf(S, p.folder)} at <span class="mono">${p.commit}</span>${p.dirty ? ' with ' + many(p.dirty, 'uncommitted file') : ''}`}</div></div>
  <${Mini} p=${p} /><div class="right small"><div>${took(p)}</div><div class="dim">${ago(p.updated || p.created)}</div></div></a>`; })}</div>`;

function Pipelines({ S }) {
  const [tab, setTab] = useState('all'), [running, run] = useState(false);
  const groups = { all: S.pipelines, active: S.pipelines.filter(p => ['running', 'waiting'].includes(p.state)), failed: S.pipelines.filter(p => p.state === 'failed') };
  return html`<div class="page"><div class="head"><div class="grow"><h1>Pipelines</h1><p class="dim">Builds and tests from every AI appear here by themselves, grouped by folder. You can also run your own.</p></div><button class="btn main" onClick=${() => run(true)}>Run pipeline</button></div>
    <div class="tabs" role="tablist">${[['all', 'All'], ['active', 'Running'], ['failed', 'Failed']].map(([k, w]) => html`<button role="tab" aria-selected=${tab === k} onClick=${() => setTab(k)}>${w} <span class="count">${groups[k].length}</span></button>`)}</div>
    ${groups[tab].length ? html`<${PipeList} S=${S} items=${groups[tab]} />` : html`<${Empty} title=${{ all: 'No pipelines yet', active: 'Nothing is running', failed: 'No failures' }[tab]}><p>A pipeline runs the project's own checks: ${S.config.jobs.map(j => j.name.toLowerCase()).join(', ')}.</p>${tab === 'all' && html`<button class="btn main" onClick=${() => run(true)}>Run pipeline</button>`}<//>`}
    ${running && html`<${RunPipeline} S=${S} close=${() => run(false)} />`}</div>`;
}

function RunPipeline({ S, agent, close }) {
  const [folder, setFolder] = useState(agent ? agent.folder : S.project.worktrees[0]?.path), [jobs, setJobs] = useState(S.config.presets[0].jobs), [error, fail] = useState(''), [busy, setBusy] = useState(false);
  const engine = S.config.jobs.some(j => j.engine && jobs.includes(j.id)), same = p => p.jobs.length === jobs.length && p.jobs.every(j => jobs.includes(j));
  const submit = async e => { e.preventDefault(); setBusy(true); try { const r = await api('pipeline', { folder, jobs, agent: agent?.id }); await refresh(); close(); go('pipelines/' + r.id); } catch (x) { fail(x.message); setBusy(false); } };
  return html`<${Dialog} title=${agent ? 'Run checks' : 'Run pipeline'} close=${close}><form class="form" style="padding:0" onSubmit=${submit}>
    ${agent ? html`<p class="dim">On the work of ${agent.title}, including its uncommitted changes.</p>` : html`<label class="field"><span>Folder</span><select id="p-folder" value=${folder} onChange=${e => setFolder(e.target.value)}>${S.project.worktrees.map(w => html`<option value=${w.path}>${w.name}${w.branch ? ' on ' + w.branch : ''}</option>`)}</select><small>Uncommitted changes are included.</small></label>`}
    <div class="seg">${S.config.presets.map(p => html`<button type="button" class="btn ${same(p) ? 'main' : ''}" aria-pressed=${same(p)} onClick=${() => setJobs(p.jobs)}>${p.name}</button>`)}</div>
    <div class="two">${S.config.stages.map(s => html`<div class="field" key=${s}><span>${s}</span>${S.config.jobs.filter(j => j.stage === s).map(j => html`<label class="check"><input type="checkbox" checked=${jobs.includes(j.id)} onChange=${e => setJobs(e.target.checked ? [...jobs, j.id] : jobs.filter(x => x !== j.id))} /><span>${j.name}<small>${j.about}</small></span></label>`)}</div>`)}</div>
    ${engine && S.project.unreal && html`<div class="note in"><${Icon} name="alert" /><span>Unreal is open. Save and stop Play mode first. If the build changes this folder's code, restart the editor after.</span></div>`}
    ${error && html`<p class="msg error" role="alert">${error}</p>`}
    <div class="end"><button type="button" class="btn" onClick=${close}>Cancel</button><button class="btn main" id="p-go" disabled=${busy || !jobs.length}>Run ${many(jobs.length, 'job')}</button></div></form><//>`;
}

function Pipeline({ S, id, picked }) {
  const p = S.pipelines.find(x => String(x.id) === id);
  if (!p) return html`<div class="page"><${Empty} title="This pipeline is no longer kept"><a class="btn" href="#/pipelines">Back to pipelines</a><//></div>`;
  const job = p.jobs.find(j => j.id === picked) || p.jobs.find(j => j.state === 'failed') || p.jobs.find(j => j.state === 'running') || p.jobs.filter(j => j.started).at(-1) || p.jobs[0];
  const live = ['running', 'waiting'].includes(p.state), a = S.agents.find(x => x.id === p.agent);
  const log = picked ? picked !== 'map' : p.state === 'failed'; // a failure opens on its log, anything else on the work
  return html`<div class="page">
    <div class="head"><div class="grow"><div class="crumb"><a href="#/pipelines">Pipelines</a> / ${p.recorded ? nameOf(S, p.folder) : '#' + p.id}</div><h1 class="wrapany">${pipeTitle(S, p, a)}</h1>
      <p class="dim wrapany">${nameOf(S, p.folder)}${p.branch ? ' on ' + p.branch : ''}${p.recorded ? `. ${score(p)}, recorded from ${many(p.runs, 'run')}` : html` at <span class="mono">${p.commit}</span>${p.dirty ? ' with ' + many(p.dirty, 'uncommitted file') : ''}`}. Started ${ago(p.created)}${took(p) ? `, ${live ? 'running for' : 'took'} ${took(p)}` : ''}.</p></div>
      <${Pill} of=${p.state} map=${PIPE} />${a && html`<a class="btn" href="#/agents/${a.id}">Open agent</a>`}${live && !p.recorded && html`<${Button} tone="danger" run=${() => api('cancel', { pipeline: p.id })}>Cancel<//>`}</div>
    <div class="graph">${p.stages.map(s => html`<div class="stage" key=${s}><h3>${s}</h3>${p.jobs.filter(j => j.stage === s).map(j => html`<button class="jobbox" aria-pressed=${log && j === job} onClick=${() => go(`pipelines/${p.id}/${j.id}`)}><${Dot} tone=${PIPE[j.state][0]} title=${PIPE[j.state][1]} /><span class="grow">${j.name}</span><span class="dim small">${j.started ? span((j.ended || NOW) - j.started) : ''}</span></button>`)}</div>`)}</div>
    <div class="tabs" role="tablist"><button role="tab" aria-selected=${!log} onClick=${() => go('pipelines/' + p.id + '/map')}>What was done</button><button role="tab" aria-selected=${log} onClick=${() => go(`pipelines/${p.id}/${job.id}`)}>Job log: ${job.name}</button></div>
    ${log ? html`<${Log} p=${p} job=${job} agent=${a} live=${live} key=${p.id + job.id} />` : html`<${LedHere} S=${S} p=${p} />`}</div>`;
}

function Log({ p, job, agent, live }) {
  const [log, set] = useState({ text: '', next: 0, attempt: 0 }), ref = useRef(), at = useRef(log), follow = useRef(true);
  usePoll(async alive => { const d = await api(`log?pipeline=${p.id}&job=${encodeURIComponent(job.id)}&from=${at.current.next}&attempt=${at.current.attempt}`); if (!alive() || (!d.text && d.attempt === at.current.attempt)) return;
    at.current = { ...d, text: d.attempt === at.current.attempt ? at.current.text + d.text : d.text, cut: d.cut || (d.attempt === at.current.attempt && at.current.cut) }; set(at.current); }, job.state === 'running' ? 1000 : 0, [job.state, job.attempt]);
  useEffect(() => { if (follow.current && ref.current) ref.current.scrollTop = ref.current.scrollHeight; }, [log.text]);
  const all = useMemo(() => log.text.replace(/\n$/, '').split('\n'), [log.text]), lines = all.slice(-3000);
  return html`<section class="term" aria-label="${job.name} log"><div class="bar"><b>${job.name}</b><span class="grow small">${job.note || { running: 'Running', waiting: job.engine ? 'Waiting for its turn. Unreal jobs run one at a time.' : 'Waiting for its turn', passed: 'Passed' }[job.state]}${job.attempt > 1 ? ` Attempt ${job.attempt}.` : ''}</span>
    ${!live && job.state === 'failed' && agent && agent.state !== 'done' && html`<${Button} run=${async () => { const r = await api('fix', { pipeline: p.id, job: job.id }); toast('Sent the failure to the agent.'); go('agents/' + r.id); }}>Ask agent to fix<//>`}
    ${!live && !p.recorded && html`<${Button} run=${() => api('retry', { pipeline: p.id, job: job.id })}>${job.started ? 'Run again' : 'Run now'}<//>`}</div>
    <pre ref=${ref} tabindex="0" onScroll=${e => { const t = e.target; follow.current = t.scrollHeight - t.scrollTop - t.clientHeight < 40; }}>${(log.cut || all.length > 3000) && html`<div class="small" style="padding:0 14px 8px">Showing the end of a long log.</div>`}${log.text ? lines.map(l => html`<span class=${/\b(error|fatal)\b|^FAIL|Traceback/i.test(l) && !/\b0 error/i.test(l) ? 'e' : /\bwarning\b/i.test(l) ? 'w' : ''}>${l || ' '}</span>`) : html`<div style="padding:0 14px">${job.started ? 'No output yet.' : 'This job has not run.'}</div>`}</pre></section>${job.shots?.length > 0 && html`<h2>${many(job.shots.length, 'screenshot')}</h2><div class="shots">${job.shots.slice(0, 60).map(f => { const src = `/api/shot?run=${encodeURIComponent(job.id)}&file=${encodeURIComponent(f)}`; return html`<a href=${src} target="_blank" rel="noopener"><img loading="lazy" src=${src} alt="" /><span class="small">${f.replace(/\.\w+$/, '')}</span></a>`; })}</div>`}`;
}

// ---- work map: an Obsidian-style canvas of what was done
const KIND = { added: 'Added', improved: 'Improved', fixed: 'Fixed', tested: 'Tested', engine: 'In the editor', helper: 'Helpers', checks: 'Pipelines', review: 'Reviews', looked: 'Looked into', note: 'Reported' };
const CARD = { w: 248, h: 142, gx: 44, gy: 34, cols: 4, ask: 236 };

// One row per request from you, with its steps flowing to the right and wrapping like text.
function layout(turns, hidden) {
  const nodes = [], edges = [], groups = []; let y = 0, before = null;
  turns.forEach((t, ti) => {
    const steps = t.steps.filter(s => !hidden.has(s.kind));
    const ask = { id: 'a' + ti, x: 0, y, w: CARD.ask, h: CARD.h, ask: t.ask || 'Before the first request', at: t.at };
    nodes.push(ask); if (before) edges.push([before, ask.id, 'down']); before = ask.id;
    let from = ask.id;
    steps.forEach((s, i) => { const col = i % CARD.cols, row = Math.floor(i / CARD.cols), id = s.key + ':' + ti + ':' + i;
      nodes.push({ id, x: CARD.ask + 72 + col * (CARD.w + CARD.gx), y: y + row * (CARD.h + CARD.gy), w: CARD.w, h: CARD.h, step: s });
      edges.push([from, id, i && !col ? 'wrap' : 'right']); from = id; });
    const rows = Math.max(1, Math.ceil(steps.length / CARD.cols)), h = rows * (CARD.h + CARD.gy) - CARD.gy;
    if (steps.length) groups.push({ x: CARD.ask + 48, y: y - 18, w: Math.min(steps.length, CARD.cols) * (CARD.w + CARD.gx) - CARD.gx + 48, h: h + 36 });
    y += h + 74;
  });
  return { nodes, edges, groups, w: Math.max(CARD.ask, ...groups.map(g => g.x + g.w)), h: y - 74 };
}
function wire(a, b, how) {
  if (how === 'right') { const x1 = a.x + a.w, y1 = a.y + a.h / 2, x2 = b.x, y2 = b.y + b.h / 2, d = Math.max(24, Math.abs(x2 - x1) / 2); return `M${x1} ${y1}C${x1 + d} ${y1} ${x2 - d} ${y2} ${x2 - 3} ${y2}`; }
  const x1 = a.x + a.w / 2, y1 = a.y + a.h, x2 = b.x + b.w / 2, y2 = b.y, d = Math.max(14, Math.abs(y2 - y1) / 2); return `M${x1} ${y1}C${x1} ${y1 + d} ${x2} ${y2 - d} ${x2} ${y2 - 3}`;
}
const base = p => p.split('/').pop();
function exportCanvas(title, g, at) { // JSON Canvas, the open format Obsidian uses
  const color = { added: '4', improved: '5', fixed: '2', tested: '6', checks: '6', review: '3' };
  const text = n => n.step ? `**${KIND[n.step.kind]}**\n${n.step.title}${n.step.said ? '\n\n' + n.step.said : ''}${n.step.files.length ? '\n\n' + n.step.files.slice(0, 6).map(f => '`' + base(f.path) + '`').join(' ') : ''}` : n.ask;
  const data = { nodes: [...g.groups.map((r, i) => ({ id: 'g' + i, type: 'group', x: r.x, y: r.y, width: r.w, height: r.h })), ...g.nodes.map(n => ({ id: n.id, type: 'text', ...at(n), width: n.w, height: n.h + 40, text: text(n), ...(n.step && color[n.step.kind] ? { color: color[n.step.kind] } : {}) }))],
    edges: g.edges.map(([a, b, how], i) => ({ id: 'e' + i, fromNode: a, toNode: b, fromSide: how === 'right' ? 'right' : 'bottom', toSide: how === 'right' ? 'left' : 'top' })) };
  const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([JSON.stringify(data, null, 1)], { type: 'application/json' })); a.download = title.replace(/[^\w -]+/g, '').trim().slice(0, 60) + '.canvas'; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

function WorkMap({ source, until, current }) {
  const [d, set] = useState(null), [hidden, hide] = useState(new Set(['looked'])), [all, showAll] = useState(false), [moved, move] = useState({}), [open, setOpen] = useState(null), [error, fail] = useState('');
  const [v, setV] = useState({ x: 0, y: 0, k: 1 }), box = useRef(), drag = useRef(null), fitted = useRef('');
  const load = async (live = () => true) => { try { const r = await api('map?source=' + encodeURIComponent(source)); if (live()) { set(r); fail(''); } } catch (e) { if (live()) fail(e.message); } };
  usePoll(load, 5000, [source]);
  const turns = useMemo(() => d ? d.turns.filter(t => !until || !t.at || t.at <= until).map(t => until ? { ...t, steps: t.steps.filter(s => !s.at || s.at <= until) } : t) : [], [d, until]);
  // Requests that led to nothing visible would only be empty boxes, so leave them out.
  const busy = useMemo(() => turns.filter(t => t.steps.some(s => !hidden.has(s.kind))), [turns, hidden]), useful = busy.length ? busy : turns, shown = all ? useful : useful.slice(-8);
  const g = useMemo(() => layout(shown, hidden), [useful, hidden, all]);
  const at = n => ({ x: n.x + (moved[n.id]?.x || 0), y: n.y + (moved[n.id]?.y || 0) }), byId = Object.fromEntries(g.nodes.map(n => [n.id, { ...n, ...at(n) }]));
  // Open at a readable size on the newest work; the whole map is one click away.
  const fit = whole => { const r = box.current?.getBoundingClientRect(); if (!r) return; const wide = Math.min(1, (r.width - 48) / g.w), k = whole ? Math.max(.12, Math.min(wide, (r.height - 48) / g.h)) : Math.max(.62, wide);
    setV({ k, x: Math.max(24, (r.width - g.w * k) / 2), y: g.h * k < r.height - 48 ? 28 : whole ? 24 : r.height - g.h * k - 28 }); };
  useEffect(() => { const key = source + all; if (d && g.nodes.length && fitted.current !== key) { fitted.current = key; fit(false); } }, [d, all, source]);
  const zoom = (f, cx, cy) => setV(o => { const k = Math.min(2, Math.max(.12, o.k * f)), r = box.current.getBoundingClientRect(), x = cx ?? r.width / 2, y = cy ?? r.height / 2; return { k, x: x - (x - o.x) * k / o.k, y: y - (y - o.y) * k / o.k }; });
  useEffect(() => { const el = box.current; if (!el) return; const wheel = e => { e.preventDefault(); const r = el.getBoundingClientRect(); if (e.ctrlKey || e.metaKey) zoom(Math.exp(-e.deltaY / 300), e.clientX - r.left, e.clientY - r.top); else setV(o => ({ ...o, x: o.x - (e.shiftKey ? e.deltaY : e.deltaX), y: o.y - (e.shiftKey ? 0 : e.deltaY) })); };
    el.addEventListener('wheel', wheel, { passive: false }); return () => el.removeEventListener('wheel', wheel); }, [!!d]);
  const down = (e, id) => { if (e.button) return; e.stopPropagation(); box.current.setPointerCapture(e.pointerId); drag.current = { id, x: e.clientX, y: e.clientY, from: id ? moved[id] || { x: 0, y: 0 } : v, far: false }; };
  const moving = e => { const s = drag.current; if (!s) return; const dx = e.clientX - s.x, dy = e.clientY - s.y; if (!s.far && Math.hypot(dx, dy) < 4) return; s.far = true; if (s.id) move(m => ({ ...m, [s.id]: { x: s.from.x + dx / v.k, y: s.from.y + dy / v.k } })); else setV(o => ({ ...o, x: s.from.x + dx, y: s.from.y + dy })); };
  const up = () => { const s = drag.current; drag.current = null; if (s && !s.far) setOpen(s.id || null); };
  if (error) return html`<${Empty} title="The map could not be loaded"><p>${error}</p><//>`;
  if (!d) return html`<p class="dim">Loading the map</p>`;
  if (!turns.length) return html`<${Empty} title="Nothing to map yet"><p>Cards appear as the work happens.</p><//>`;
  const counts = {}; for (const t of turns) for (const s of t.steps) counts[s.kind] = (counts[s.kind] || 0) + 1;
  const picked = open && byId[open], s = picked?.step;
  return html`<div class="mapwrap"><div class="mapbar">${Object.entries(KIND).filter(([k]) => counts[k]).map(([k, w]) => html`<button class="chip k-${k}" aria-pressed=${!hidden.has(k)} onClick=${() => { const n = new Set(hidden); n.has(k) ? n.delete(k) : n.add(k); hide(n); }}>${w} ${counts[k]}</button>`)}<span class="grow" />
      ${useful.length > 8 && html`<button class="btn" onClick=${() => showAll(!all)}>${all ? 'Latest only' : `All ${useful.length} requests`}</button>`}
      ${d.unnamed > 0 && html`<${Button} title="Sends these steps to Claude Haiku, using a little of your Claude plan" run=${async () => { const r = await api('name-steps', { source }); await load(); toast(`Named ${many(r.named, 'step')}.`); }}>Name ${d.unnamed > 60 ? 'latest 60' : d.unnamed} with AI<//>`}
      <button class="btn" onClick=${() => exportCanvas(d.title, g, at)}>Save for Obsidian</button></div>
    <div class="canvas" ref=${box} onPointerDown=${e => down(e, null)} onPointerMove=${moving} onPointerUp=${up} onPointerCancel=${() => { drag.current = null; }} style=${{ backgroundPosition: `${v.x}px ${v.y}px`, backgroundSize: `${22 * v.k}px ${22 * v.k}px` }}>
      <div class="world" style=${{ transform: `translate(${v.x}px,${v.y}px) scale(${v.k})` }}>
        ${g.groups.map(r => html`<div class="mgroup" style=${{ left: r.x + 'px', top: r.y + 'px', width: r.w + 'px', height: r.h + 'px' }} />`)}
        <svg class="wires" width="1" height="1"><defs><marker id="tip" viewBox="0 0 8 8" refX="6" refY="4" markerWidth="7" markerHeight="7" orient="auto"><path d="M1 1l6 3-6 3z" /></marker></defs>${g.edges.map(([a, b, how]) => html`<path d=${wire(byId[a], byId[b], how)} marker-end="url(#tip)" />`)}</svg>
        ${g.nodes.map(n => { const p = at(n), st = n.step; return html`<div key=${n.id} role="button" tabindex="0" class="card ${st ? 'k-' + st.kind : 'ask'} ${open === n.id ? 'on' : ''} ${st?.pipeline && String(st.pipeline) === String(current) ? 'here' : ''}" style=${{ left: p.x + 'px', top: p.y + 'px', width: n.w + 'px', height: n.h + 'px' }} onPointerDown=${e => down(e, n.id)} onKeyDown=${e => { if (e.key === 'Enter') setOpen(n.id); }}>
          <div class="ktop"><b>${st ? KIND[st.kind].replace(/s$/, st.pipeline || st.kind === 'review' ? '' : 's') : 'You asked'}</b>${st?.state ? html`<${Pill} of=${st.state} map=${{ ...AGENT, ...PIPE, ...(st.kind === 'review' ? { passed: ['ok', 'Approved'], failed: ['bad', 'Needs work'] } : {}) }} />` : st?.errors && st.tests ? html`<span class="small" style="color:var(--bad)">hit errors</span>` : n.at ? html`<span class="small dim">${ago(n.at)}</span>` : ''}</div>
          <div class="ktitle">${st ? st.title : n.ask}</div>
          ${st && (st.jobs ? html`<div class="files">${st.jobs.slice(0, 7).map(j => html`<${Dot} tone=${PIPE[j.state][0]} title=${j.name + ': ' + PIPE[j.state][1]} />`)}</div>` : st.files.length ? html`<div class="files">${st.files.slice(0, 2).map(f => html`<span class="fchip">${base(f.path)}</span>`)}${st.files.length > 2 ? html`<span class="small dim">+${st.files.length - 2}</span>` : ''}</div>` : st.said && st.said !== st.title ? html`<div class="said">${st.said}</div>` : '')}</div>`; })}
      </div>
      <div class="zoom" onPointerDown=${e => e.stopPropagation()}><button class="btn" aria-label="Zoom in" onClick=${() => zoom(1.25)}>+</button><button class="btn" aria-label="Zoom out" onClick=${() => zoom(.8)}>-</button><button class="btn" onClick=${() => fit(true)}>Fit all</button></div>
      ${picked && html`<aside class="detail" onPointerDown=${e => e.stopPropagation()} onWheel=${e => e.stopPropagation()}><div class="head"><b class="grow">${s ? KIND[s.kind] : 'You asked'}</b><button class="btn" onClick=${() => setOpen(null)}>Close</button></div>
        <h2 class="wrapany">${s ? s.title : ''}</h2>${s?.link && html`<a class="btn" href="#/${s.link}">Open ${s.kind === 'review' ? 'review' : 'pipeline'}</a>`}
        ${(s ? s.text : picked.ask) && html`<div class="msg">${rich(s ? s.text : picked.ask)}</div>`}
        ${s?.jobs && html`<ul class="plain">${s.jobs.map(j => html`<li><${Dot} tone=${PIPE[j.state][0]} title="" /> ${j.name}: ${PIPE[j.state][1].toLowerCase()}</li>`)}</ul>`}
        ${s?.files.length > 0 && html`<div><b>Files</b><ul class="plain">${s.files.map(f => html`<li class="mono wrapany">${f.path}${f.new ? ' (new)' : ''}</li>`)}</ul></div>`}
        ${s?.count > 0 && html`<details class="tools"><summary>${many(s.count, 'action')}${s.errors ? ', ' + many(s.errors, 'error') : ''}</summary>${s.actions.map(a => html`<div><b>${a.name}</b> ${a.text}</div>`)}</details>`}</aside>`}
    </div></div>`;
}

function MapPage({ S, id }) {
  const list = [...S.agents.filter(a => a.role === 'worker').map(a => ({ id: 'agent-' + a.id, title: a.title, ai: a.provider, folder: a.folder, at: a.ended || a.started })), ...S.external.map(e => ({ id: 'session-' + e.id, title: e.title, ai: e.provider, folder: e.folder, at: e.changed }))].sort((a, b) => b.at - a.at);
  const now = list.find(x => x.id === id) || list[0];
  return html`<div class="page wide"><div class="head"><div class="grow"><h1>Work map</h1><p class="dim">What was done along the way. Drag to move around, Ctrl and scroll to zoom, click a card for details.</p></div>
    ${now && html`<select class="auto" style="max-width:min(420px,100%)" aria-label="Whose work" value=${now.id} onChange=${e => go('map/' + e.target.value)}>${list.map(x => html`<option value=${x.id}>${x.title.slice(0, 60)} (${AI[x.ai]}, ${nameOf(S, x.folder)})</option>`)}</select>`}</div>
    ${now ? html`<${WorkMap} source=${now.id} key=${now.id} />` : html`<${Empty} title="No work to map yet"><p>Start an agent, or open Claude, Codex or Gemini in the project.</p><//>`}</div>`;
}

// A pipeline checks one agent's work, or whatever sessions were open in its folder.
function LedHere({ S, p }) {
  const exact = S.external.filter(e => e.folder === p.folder), near = exact.length ? exact : S.external.filter(e => e.changed > p.created), [pick, set] = useState(null);
  const source = p.agent && S.agents.some(a => a.id === p.agent) ? 'agent-' + p.agent : near.length ? 'session-' + (pick || near[0].id) : null;
  if (!source) return html`<${Empty} title="No recorded work in this folder"><p>The map appears for pipelines on an agent's work, or in a folder where you used Claude, Codex or Gemini in the last day.</p><//>`;
  return html`<div class="chat">${!p.agent && near.length > 1 && html`<select class="auto" style="max-width:100%;align-self:start" aria-label="Session" value=${pick || near[0].id} onChange=${e => set(e.target.value)}>${near.map(e => html`<option value=${e.id}>${e.title.slice(0, 70)} (${AI[e.provider]})</option>`)}</select>`}<${WorkMap} source=${source} until=${p.updated || p.created} current=${p.id} key=${source} /></div>`;
}

// ---- other pages
function Branches({ S }) {
  const [folder, run] = useState(null), { worktrees, overlaps } = S.project;
  return html`<div class="page"><div class="head"><h1 class="grow">Folders and branches</h1></div>
    ${overlaps.length > 0 && html`<h2>Changed in more than one place</h2><p class="dim">These will probably conflict when merged. Merge one folder at a time.</p><div class="list scroll"><table><thead><tr><th>File</th><th>Folders</th></tr></thead><tbody>${overlaps.slice(0, 80).map(o => html`<tr><td class="mono wrapany">${o.file}</td><td>${o.folders.join(', ')}</td></tr>`)}</tbody></table></div>`}
    <h2>All folders</h2><div class="list scroll"><table><thead><tr><th>Folder</th><th>Branch</th><th>Uncommitted</th><th>Last pipeline</th></tr></thead><tbody>${worktrees.map(w => { const p = S.pipelines.find(x => x.folder === w.path); return html`<tr><td><b>${w.name}</b></td><td class="mono wrapany">${w.branch || 'none'}</td><td>${w.files.length ? many(w.files.length, 'file') : 'Clean'}</td><td>${p ? html`<a href="#/pipelines/${p.id}"><${Pill} of=${p.state} map=${PIPE} /></a>` : html`<span class="dim">None</span>`}</td></tr>`; })}</tbody></table></div></div>`;
}

function Manager({ S }) {
  const checks = S.agents.filter(a => a.role === 'manager'), [full, set] = useState(null), now = checks[0];
  usePoll(async live => { if (!now) return; const d = await api('agent?id=' + now.id); if (live()) set(d); }, 0, [now?.id, now?.version, now?.state]);
  const report = full?.id === now?.id && full?.events.filter(e => e.kind === 'text').at(-1), busy = now && ['working', 'stalled'].includes(now.state);
  return html`<div class="page"><div class="head"><div class="grow"><h1>Manager</h1><p class="dim">An AI that reads every agent's status and tells you who is stuck, what overlaps and what to do next. It never changes anything.</p></div><${Button} tone="main" run=${() => api('manager', {})} disabled=${busy}>${busy ? 'Checking' : 'Check now'}<//></div>
    <label class="check"><input type="checkbox" checked=${S.auto_manager} onChange=${e => act(() => api('auto', { on: e.target.checked }))} /><span>Check every 30 minutes while agents work<small>Each check uses some of your Claude plan.</small></span></label>
    ${!now ? html`<${Empty} title="No reports yet"><p>Ask for one when a few agents are running.</p><//>` : html`<div class="list"><div class="item"><div class="head"><b class="grow">Latest report</b><span class="dim small">${ago(now.ended || now.started)}</span></div>${busy ? html`<span><${Pill} of="working" map=${AGENT} /></span>` : html`<div class="msg">${now.error || (report ? rich(report.text) : 'Loading')}</div>`}<a class="small" style="color:var(--brand)" href="#/agents/${now.id}">Open full conversation</a></div></div>`}</div>`;
}

const STARTER = '---\nname: my-skill\ndescription: When to use this skill.\n---\n\n# Steps\n1. \n';
function Skills() {
  const [all, setAll] = useState(null), [f, set] = useState(null);
  const load = async name => { const list = await api('skills'); setAll(list); const s = list.find(x => x.name === name) || list[0]; set(s ? { ...s } : { name: '', text: STARTER, new: true }); };
  useEffect(() => { load().catch(e => toast(e.message)); }, []);
  if (!all || !f) return html`<div class="page dim">Loading</div>`;
  const save = e => { e.preventDefault(); act(async () => { await api('skill', { name: f.name, new: f.new, text: f.new ? f.text.replace(/^name:.*$/m, 'name: ' + f.name) : f.text }); await load(f.name); toast('Skill saved.'); }); };
  return html`<div class="page"><div class="head"><div class="grow"><h1>Skills</h1><p class="dim">Instructions you can give any agent when you start it. Saved in .agents/skills; commit them to share with Alon.</p></div><button class="btn main" onClick=${() => set({ name: '', text: STARTER, new: true })}>New skill</button></div>
    <div class="cols"><div class="list">${all.map(s => html`<button class="pick" aria-pressed=${s.name === f.name} onClick=${() => set({ ...s })}><b>${s.name}</b><div class="dim small">${s.description.length > 110 ? s.description.slice(0, 110) + ' …' : s.description}</div></button>`)}</div>
    <form class="form" style="padding:0" onSubmit=${save}><label class="field"><span>Name</span><input required pattern="[a-z0-9][a-z0-9\\-]+" value=${f.name} readonly=${!f.new} onInput=${e => set({ ...f, name: e.target.value })} autocomplete="off" />${f.new && html`<small>Lowercase letters, numbers and dashes</small>`}</label>
      <label class="field"><span>Instructions</span><textarea class="mono" rows="22" required spellcheck=${false} value=${f.text} onInput=${e => set({ ...f, text: e.target.value })} /></label><div class="end"><button class="btn main">Save skill</button></div></form></div></div>`;
}

function Team() {
  const [t, set] = useState(null);
  useEffect(() => { api('team?fetch=0').then(set, e => toast(e.message)); }, []);
  if (!t) return html`<div class="page dim">Loading</div>`;
  return html`<div class="page"><div class="head"><div class="grow"><h1>You and Alon</h1><p class="dim">${t.note || (t.behind ? `GitHub has ${many(t.behind, 'commit')} you do not have yet.` : 'You had everything at the last GitHub check.')}${t.ahead ? ` You have ${many(t.ahead, 'commit')} to push.` : ''}</p></div><${Button} run=${async () => set(await api('team?fetch=1'))}>Check GitHub<//></div>
    ${t.pulls.length > 0 && html`<h2>Open pull requests</h2><div class="list">${t.pulls.map(p => html`<a class="item" target="_blank" rel="noopener" href=${/^https:/.test(p.url) ? p.url : '#'}><b>${p.title}</b><span class="dim small">#${p.number} by ${p.author?.login || 'unknown'}</span></a>`)}</div>`}
    <h2>Recent commits on main</h2><div class="list">${t.commits.map(c => html`<div class="item"><div class="title">${c.subject}</div><div class="dim small">${c.author}, ${ago(+c.at)}, <span class="mono">${c.hash}</span></div></div>`)}</div></div>`;
}

// ---- frame
function Notes({ S }) {
  const notes = [], o = S.project.overlaps;
  for (const [p, w] of Object.entries(S.limits)) for (const [k, v] of Object.entries(w)) if (v >= 90) notes.push(html`${AI[p]} has used ${v}% of its ${k === '5h' ? '5-hour' : 'weekly'} limit.`);
  if (o.length) notes.push(html`${many(o.length, 'file')} changed in more than one folder. <a href="#/branches">See which</a>`);
  const main = S.agents.find(a => a.state === 'working' && a.access !== 'read' && nameOf(S, a.folder) === 'main folder');
  if (main && S.external.some(e => e.active)) notes.push(html`${main.title} is editing the main folder while one of your terminal sessions is active.`);
  return notes.length > 0 && html`<div class="note" role="status"><${Icon} name="alert" /><span>${notes.map((n, i) => html`${i ? ' ' : ''}${n}`)}</span></div>`;
}

function App() {
  const [S, set] = useState(null), [down, setDown] = useState(false), [hash, setHash] = useState(location.hash), [note, setNote] = useState('');
  const timer = useRef();
  toast = text => { setNote(text); clearTimeout(timer.current); timer.current = setTimeout(() => setNote(''), 6000); };
  refresh = async () => { const d = await api('state'); NOW = d.now; set(d); };
  useEffect(() => { const f = () => { setHash(location.hash); document.querySelector('.body')?.scrollTo(0, 0); }; addEventListener('hashchange', f); return () => removeEventListener('hashchange', f); }, []);
  usePoll(async () => { try { await refresh(); setDown(false); } catch { setDown(true); } }, 1500, []);
  const [page = 'agents', id, sub] = hash.replace(/^#\/?/, '').split('/').filter(Boolean);
  if (!S) return html`<div class="page">${down ? 'The hub is not running. Start it with: python3 -B Tools/agents/hub.py' : ''}</div>`;
  const need = S.agents.filter(a => a.role === 'worker' && ['waiting', 'failed'].includes(a.state)).length, busy = S.external.filter(e => e.active).length + S.agents.filter(a => a.state === 'working').length, live = S.pipelines.filter(p => ['running', 'waiting'].includes(p.state)).length;
  const nav = [['agents', 'Agents', need || busy], ['pipelines', 'Pipelines', live], ['map', 'Work map'], ['branches', 'Branches'], ['manager', 'Manager'], ['skills', 'Skills'], ['team', 'Team']];
  const view = page === 'sessions' ? html`<${Session} S=${S} id=${id} key=${id} />` : page === 'agents' && id ? html`<${Agent} S=${S} id=${id} key=${id} />` : page === 'pipelines' && id ? html`<${Pipeline} S=${S} id=${id} picked=${sub} />` : page === 'map' ? html`<${MapPage} S=${S} id=${id} />` : html`<${{ agents: Agents, pipelines: Pipelines, branches: Branches, manager: Manager, skills: Skills, team: Team }[page] || Agents} S=${S} />`;
  return html`<div class="frame"><aside class="side"><a class="logo" href="#/agents"><img src="/logo.png" alt="Duck agent hub" /></a>
    <nav class="nav" aria-label="Main">${nav.map(([k, w, n]) => html`<a href="#/${k}" aria-current=${page === k || (k === 'agents' && page === 'sessions') ? 'page' : null}><${Icon} name=${k} />${w}${n > 0 && html`<span class="count ${k === 'agents' && need ? 'hot' : 'busy'}">${n}</span>`}</a>`)}</nav>
    <div class="usage">${Object.keys(AI).filter(p => Object.keys(S.limits[p] || {}).length).map(p => [p, S.limits[p]]).map(([p, w]) => html`<div><b>${AI[p]} plan used</b>${Object.entries(w).map(([k, v]) => html`<div class="m"><span>${k}</span><span class="meter ${v >= 80 ? 'high' : ''}"><i style=${{ width: Math.min(v, 100) + '%' }} /></span><span class="right">${v}%</span></div>`)}</div>`)}</div></aside>
    <main class="body">${down ? html`<div class="note" role="alert"><${Icon} name="alert" /><span>Lost the hub. Start it again with: python3 -B Tools/agents/hub.py</span></div>` : html`<${Notes} S=${S} />`}${view}</main>
    ${note && html`<div class="toast" role="alert">${note}</div>`}</div>`;
}
render(html`<${App} />`, document.getElementById('app'));
}
