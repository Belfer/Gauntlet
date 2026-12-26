// Generates the Wren API reference (docs/scripting/api/*.md) from the engine's script modules
// (engine/wren/*.wren) and the page templates (api/*.md).
//
//   node scripts/api-docs.mjs           write the pages
//   node scripts/api-docs.mjs --check   fail if a member is undocumented, a marker or doc
//                                       comment is wrong, or the pages on disk are out of date
//
// The member tables come from the code, so the reference can't drift from the engine; the
// prose around them is written in the templates.
//
// In a .wren file:
//   /// Text      documents the member below (several lines join into one paragraph).
//                 Members right below it with no doc comment and no blank line between share
//                 its row: a setter under its getter, overloads, a run of enum values.
//   /// @internal leaves the member below (and its row) out of the docs.
//   //! Name      puts the members below, up to the end of the class or the next //!, in the
//                 group Name. It needs the space: //!=(other) is commented-out code.
//   /// @values   above a class: an enumeration, listed by its values, which need no doc
//                 comments of their own.
//   /// @internal above a class: the whole class is left out.
// Members whose names start or end with _ (private by convention), and toString, are left out.
// Commented-out code (//, ////, /* */) is ignored, but a plain // line ends a row: members under it
// need a doc comment of their own.
//
// In a template, each table is a marker on a line of its own:
//   <!-- api Class -->          the members of Class that are in no group
//   <!-- api Class: Group -->   the members of Class in that group
//   <!-- api-values A, B -->    the values of the @values classes A and B, a row each
// Every documented member, and every @values class, must be in exactly one table.
import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const site = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const WREN = join(site, '..', 'engine', 'wren');
const TEMPLATES = join(site, 'api');
const OUT = join(site, 'docs', 'scripting', 'api');
const check = process.argv.includes('--check');
const problems = [];

// ---- Reading the modules ----

// The lines of the text with block comments (which nest in Wren) blanked out and string
// literals (which can hold braces) emptied. Line comments are kept: doc comments are read
// from them.
function blank(src) {
  let out = '';
  let nesting = 0;
  for (let i = 0; i < src.length; ) {
    const c = src[i];
    const n = src[i + 1];
    if (nesting > 0) {
      if (c === '/' && n === '*') nesting++;
      else if (c === '*' && n === '/') nesting--;
      else {
        out += c === '\n' ? '\n' : ' ';
        i++;
        continue;
      }
      out += '  ';
      i += 2;
    } else if (c === '/' && n === '/') {
      const end = src.indexOf('\n', i);
      const stop = end < 0 ? src.length : end;
      out += src.slice(i, stop);
      i = stop;
    } else if (c === '/' && n === '*') {
      nesting = 1;
      out += '  ';
      i += 2;
    } else if (c === '"') {
      let j = i + 1;
      while (j < src.length && src[j] !== '"' && src[j] !== '\n') j += src[j] === '\\' ? 2 : 1;
      out += '""';
      i = j + 1;
    } else {
      out += c;
      i++;
    }
  }
  return out.split('\n');
}

const OPERATOR = /^(?:[-+*/%<>=!~&|^]+|\.\.\.?|is)$/;

// One member declaration at class level, or null.
function parseMember(code) {
  let s = code.replace(/\/\/.*$/, '').trim();
  if (!s) return null;
  const foreign = /^foreign\s+/.test(s);
  s = s.replace(/^foreign\s+/, '');
  const isStatic = /^static\s+/.test(s);
  s = s.replace(/^static\s+/, '');
  let m;
  if ((m = s.match(/^construct\s+(\w+)\s*\(([^)]*)\)/))) return { kind: 'ctor', name: m[1], params: args(m[2]), isStatic: true, foreign };
  if ((m = s.match(/^\[([^\]]*)\]\s*=\s*\(([^)]*)\)/))) return { kind: 'subscriptSet', name: '[]=', params: [...args(m[1]), ...args(m[2])], isStatic, foreign };
  if ((m = s.match(/^\[([^\]]*)\]/))) return { kind: 'subscript', name: '[]', params: args(m[1]), isStatic, foreign };
  if ((m = s.match(/^([a-zA-Z_]\w*)\s*=\s*\(([^)]*)\)/))) return { kind: 'setter', name: m[1], params: args(m[2]), isStatic, foreign };
  if ((m = s.match(/^([a-zA-Z_]\w*)\s*\(([^)]*)\)/))) return { kind: 'method', name: m[1], params: args(m[2]), isStatic, foreign };
  if ((m = s.match(/^([a-zA-Z_]\w*)\s*(\{|$)/))) return { kind: 'getter', name: m[1], params: [], isStatic, foreign };
  if ((m = s.match(/^([-+*/%<>=!~&|^.]+)\s*\(([^)]*)\)/)) && OPERATOR.test(m[1])) return { kind: 'infix', name: m[1], params: args(m[2]), isStatic, foreign };
  if ((m = s.match(/^([-!~])\s*(\{|$)/))) return { kind: 'prefix', name: m[1], params: [], isStatic, foreign };
  return { kind: 'unknown', text: s };
}

function args(text) {
  return text.split(',').map((a) => a.trim()).filter(Boolean);
}

// Every class: { name, module, file, rows: [{ group, doc, members, line }], all: [member] }.
function readModules() {
  const classes = new Map();
  for (const file of readdirSync(WREN).filter((f) => f.endsWith('.wren')).sort()) {
    const module = file.slice(0, -5);
    const lines = blank(readFileSync(join(WREN, file), 'utf8').replace(/\r\n/g, '\n'));
    let depth = 0;
    let cls = null;
    let doc = null; // the doc comment being read: { text: [], internal, line }
    let row = null; // the row the next undocumented member may join
    let group = null;
    lines.forEach((line, i) => {
      const where = `engine/wren/${file}:${i + 1}`;
      const code = line.replace(/\/\/.*$/, '');
      const trimmed = line.trim();
      if (depth === 0) {
        if (/^\/\/\/(\s|$)/.test(trimmed)) {
          doc = doc || { text: [], internal: false, line: i + 1 };
          doc.text.push(trimmed.slice(3).trim());
          return;
        }
        const m = code.match(/^\s*(?:foreign\s+)?class\s+(\w+)/);
        if (m) {
          if (classes.has(m[1])) problems.push(`${where}: class ${m[1]} is also in ${classes.get(m[1]).file}`);
          const values = !!doc && doc.text.includes('@values');
          const internal = !!doc && doc.text.includes('@internal');
          if (doc && !values && !internal) problems.push(`engine/wren/${file}:${doc.line}: a class's doc comment can only be @values or @internal`);
          cls = { name: m[1], module, file: `engine/wren/${file}`, rows: [], values, internal, where };
          classes.set(m[1], cls);
          doc = null;
          row = null;
          group = null;
        }
      } else if (depth === 1 && cls) {
        if (/^\/\/\/(\s|$)/.test(trimmed)) {
          const text = trimmed.slice(3).trim();
          doc = doc || { text: [], internal: false, line: i + 1 };
          if (text === '@internal') doc.internal = true;
          else if (text) doc.text.push(text);
        } else if (/^\/\/!(\s|$)/.test(trimmed)) {
          group = trimmed.slice(3).trim() || null;
          row = null;
          if (doc) problems.push(`${where}: a doc comment above a group line documents nothing`);
          doc = null;
        } else if (code.trim().startsWith('}')) {
          // The end of the class.
        } else if (trimmed.startsWith('//')) {
          // Commented-out code or a remark: it documents nothing, and ends the row above (a member
          // under it is not part of that row), unless it sits between a doc comment and its member.
          if (!doc) row = null;
        } else if (!trimmed) {
          row = null;
          if (doc) problems.push(`engine/wren/${file}:${doc.line}: a doc comment with a blank line under it documents nothing`);
          doc = null;
        } else {
          const member = parseMember(code);
          if (!member) return;
          if (member.kind === 'unknown') {
            problems.push(`${where}: can't read this member: ${member.text}`);
            return;
          }
          member.line = i + 1;
          member.where = where;
          const hidden = member.name.startsWith('_') || member.name.endsWith('_') || member.name === 'toString';
          if (doc) {
            if (hidden && !doc.internal) problems.push(`${where}: ${member.name} is never documented (it starts or ends with _, or is toString)`);
            if (!doc.internal && !doc.text.length) problems.push(`${where}: an empty doc comment`);
            row = { group, doc: doc.text.join(' '), internal: doc.internal || hidden, members: [member], line: i + 1, cls };
            cls.rows.push(row);
            doc = null;
          } else if (hidden) {
            // Private: left out, and it doesn't join the row above.
          } else if (row) {
            row.members.push(member);
          } else {
            row = { group, doc: null, internal: false, members: [member], line: i + 1, cls };
            cls.rows.push(row);
          }
        }
      }
      depth += (code.match(/\{/g) || []).length - (code.match(/\}/g) || []).length;
    });
  }
  return classes;
}

// ---- Writing the tables ----

function signature(cls, m) {
  const p = m.params.join(', ');
  const owner = m.isStatic ? `${cls.name}.` : '';
  switch (m.kind) {
    case 'ctor': return `${cls.name}.${m.name}(${p})`;
    case 'method': return `${owner}${m.name}(${p})`;
    case 'getter': return `${owner}${m.name}`;
    case 'setter': return `${owner}${m.name}=(${p})`;
    case 'subscript': return `a[${p}]`;
    case 'subscriptSet': return `a[${m.params.slice(0, -1).join(', ')}] = ${m.params.at(-1)}`;
    case 'infix': return `a ${m.name} b`;
    case 'prefix': return `${m.name}a`;
  }
  return m.name;
}

function cell(row) {
  const sigs = row.members.map((m) => signature(row.cls, m));
  // A long run of plain values (Key.a to Key.z) reads better as its ends.
  if (sigs.length > 6 && row.members.every((m) => m.kind === 'getter')) return `\`${sigs[0]}\` … \`${sigs.at(-1)}\``;
  return sigs.map((s) => `\`${s}\``).join(', ');
}

function table(rows) {
  const esc = (t) => t.replace(/\|/g, '\\|');
  return ['| Member | Description |', '|---|---|', ...rows.map((r) => `| ${esc(cell(r))} | ${esc(r.doc)} |`)].join('\n');
}

// ---- Pages ----

const classes = readModules();
const placed = new Set();
const MARKER = /^<!-- api (\w+)(?::\s*(.+?))? -->$/;
const VALUES = /^<!-- api-values ([\w,\s]+) -->$/;
const placedValues = new Set();

function valuesTable(names, where) {
  const rows = [];
  for (const name of names) {
    const cls = classes.get(name);
    if (!cls || !cls.values) {
      problems.push(`${where}: ${name} is not a @values class`);
      continue;
    }
    if (placedValues.has(cls)) problems.push(`${where}: ${name} is already in a table`);
    placedValues.add(cls);
    const values = cls.rows.flatMap((r) => r.members).filter((m) => m.isStatic && m.kind === 'getter');
    rows.push(`| \`${name}\` | ${values.map((m) => `\`${m.name}\``).join(', ')} |`);
  }
  return ['| Class | Values |', '|---|---|', ...rows].join('\n');
}
const pages = new Map();

for (const file of readdirSync(TEMPLATES).filter((f) => f.endsWith('.md')).sort()) {
  const text = readFileSync(join(TEMPLATES, file), 'utf8').replace(/\r\n/g, '\n');
  const out = text.split('\n').map((line, i) => {
    const where = `website/api/${file}:${i + 1}`;
    const v = line.trim().match(VALUES);
    if (v) return valuesTable(v[1].split(',').map((x) => x.trim()).filter(Boolean), where);
    const m = line.trim().match(MARKER);
    if (!m) return line;
    const cls = classes.get(m[1]);
    if (!cls || cls.internal) {
      problems.push(`${where}: no class ${m[1]} in engine/wren`);
      return line;
    }
    const group = m[2] || null;
    const rows = cls.rows.filter((r) => r.group === group && !r.internal && r.doc !== null);
    if (!rows.length) {
      problems.push(`${where}: ${m[1]}${group ? `: ${group}` : ''} has no documented members`);
      return line;
    }
    for (const r of rows) {
      if (placed.has(r)) problems.push(`${where}: ${cell(r)} is already in a table`);
      placed.add(r);
    }
    return table(rows);
  });
  // After the front matter: where the page comes from.
  let body = out.join('\n');
  const note = `<!-- Generated by website/scripts/api-docs.mjs from engine/wren/*.wren and website/api/${file}. Edit those, not this file. -->\n`;
  const fm = body.match(/^---\n[\s\S]*?\n---\n/);
  body = fm ? fm[0] + '\n' + note + body.slice(fm[0].length) : note + body;
  pages.set(file, body);
}

for (const cls of classes.values()) {
  if (cls.internal) continue;
  if (cls.values) {
    if (!placedValues.has(cls)) problems.push(`${cls.where}: ${cls.name} is in no table (add <!-- api-values ${cls.name} --> to a page in website/api)`);
    continue;
  }
  for (const r of cls.rows) {
    if (r.internal) continue;
    const first = r.members[0];
    if (r.doc === null) problems.push(`${first.where}: ${cls.name}.${first.name} has no doc comment (/// ...)`);
    else if (!placed.has(r)) problems.push(`${first.where}: ${cls.name}.${first.name} is in no table (add <!-- api ${cls.name}${r.group ? `: ${r.group}` : ''} --> to a page in website/api)`);
  }
}

if (problems.length) {
  console.error(problems.join('\n'));
  console.error(`${problems.length} problem(s) in the API reference`);
  process.exit(1);
}

let stale = 0;
for (const [file, body] of pages) {
  const path = join(OUT, file);
  const old = existsSync(path) ? readFileSync(path, 'utf8').replace(/\r\n/g, '\n') : null;
  if (old === body) continue;
  if (check) {
    console.error(`docs/scripting/api/${file} is out of date: run npm run api-docs in website/`);
    stale++;
  } else writeFileSync(path, body);
}
if (stale) process.exit(1);
const count = [...classes.values()].reduce((n, c) => n + (c.values ? 1 : c.rows.filter((r) => !r.internal).length), 0);
console.log(`API reference: ${pages.size} pages, ${count} rows${check ? ', up to date' : ''}`);
