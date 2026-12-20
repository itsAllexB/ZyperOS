-- Where each person's coding tool stopped reading activity (the MCP's
-- activity tool), so each call returns only what is new
CREATE TABLE mcp_activity (
  person_id INTEGER NOT NULL REFERENCES people(id),
  client TEXT NOT NULL,
  seen_at INTEGER NOT NULL,
  PRIMARY KEY (person_id, client)
);
