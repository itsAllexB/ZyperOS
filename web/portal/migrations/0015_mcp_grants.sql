-- Each tool a person allowed, kept here at the moment of Allow, so their
-- page lists it at once (the OAuth store's own list can lag about a minute)
CREATE TABLE mcp_grants (
  id TEXT PRIMARY KEY,
  person_id INTEGER NOT NULL REFERENCES people(id),
  client TEXT NOT NULL,
  scope TEXT NOT NULL,
  created_at INTEGER NOT NULL
);
CREATE INDEX mcp_grants_person ON mcp_grants(person_id);
