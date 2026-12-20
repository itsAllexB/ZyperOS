// Send launch drafts (or a founding*.json list) to the Board: node tools/import.mjs drafts.json --to https://zyperos.com
// The token comes from the IMPORT_TOKEN environment variable, never the command line.
import { readFileSync } from "node:fs";

const [file, flag, to] = process.argv.slice(2);
if (!file || flag !== "--to" || !to) { console.error("usage: node tools/import.mjs drafts.json --to https://zyperos.com"); process.exit(2); }
if (!process.env.IMPORT_TOKEN) { console.error("set IMPORT_TOKEN first"); process.exit(2); }
const items = JSON.parse(readFileSync(file, "utf8"));
// A Founding Pack list (founding*.json) goes to its own address
const path = /founding[^/]*\.json$/.test(file) ? "/board/admin/founding" : "/board/admin/import";
const r = await fetch(new URL(path, to), { method: "POST", body: JSON.stringify(items),
  headers: { Authorization: "Bearer " + process.env.IMPORT_TOKEN, "content-type": "application/json" } });
console.log(r.status, await r.text());
process.exit(r.ok ? 0 : 1);
