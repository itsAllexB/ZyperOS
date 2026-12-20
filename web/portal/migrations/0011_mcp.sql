-- The Board's MCP server (src/mcp/): sessions, rate counters, drafts that
-- wait for their person's OK, and confirmations asked in the session.

-- One per initialize: whether the tool can show confirmation forms
CREATE TABLE mcp_sessions (
  id TEXT PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  client TEXT NOT NULL,
  client_id TEXT NOT NULL,
  elicitation INTEGER NOT NULL DEFAULT 0,
  protocol TEXT NOT NULL,
  created_at INTEGER NOT NULL,
  last_at INTEGER NOT NULL
);
-- Calls a minute and writes an hour, for each person and tool
CREATE TABLE mcp_rate (
  k TEXT PRIMARY KEY,
  n INTEGER NOT NULL,
  until INTEGER NOT NULL
);
-- A maintainer's tool's public change, waiting for that maintainer
CREATE TABLE mcp_drafts (
  id INTEGER PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  client TEXT NOT NULL,
  tool TEXT NOT NULL,
  args TEXT NOT NULL,
  summary TEXT NOT NULL,
  request_id INTEGER,
  status TEXT NOT NULL DEFAULT 'waiting' CHECK (status IN ('waiting', 'done', 'dropped')),
  result TEXT,
  created_at INTEGER NOT NULL
);
CREATE INDEX mcp_drafts_person ON mcp_drafts(person_id, status);
-- A confirmation asked in the session; its answer comes back on its own POST
CREATE TABLE mcp_elicits (
  id TEXT PRIMARY KEY,
  session_id TEXT NOT NULL,
  person_id INTEGER NOT NULL,
  draft_id INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  answer TEXT
);

-- The tool that made a change, beside its history line (not in its words)
ALTER TABLE events ADD COLUMN via TEXT;
