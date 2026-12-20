-- Every text change of an item or comment, with its old and new text
-- (src/history.js). kind: 'edit' (a person) or 'translate' (Workers AI).
CREATE TABLE edits (
  id INTEGER PRIMARY KEY,
  request_id INTEGER NOT NULL REFERENCES requests(id),
  comment_id INTEGER REFERENCES comments(id),
  field TEXT NOT NULL CHECK (field IN ('title', 'body', 'comment')),
  old TEXT NOT NULL,
  new TEXT NOT NULL,
  person_id INTEGER,
  via TEXT,
  kind TEXT NOT NULL CHECK (kind IN ('edit', 'translate')),
  created_at INTEGER NOT NULL
);
CREATE INDEX edits_request ON edits (request_id, created_at);
-- The translations made before this (src/history.js BACKFILL_SQL)
INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'title', orig_title, title, 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_title IS NOT NULL;
INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'body', orig_body, COALESCE(body, ''), 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_body IS NOT NULL;
INSERT INTO edits (request_id, comment_id, field, old, new, via, kind, created_at)
     SELECT request_id, id, 'comment', orig_body, body, 'Workers AI', 'translate', created_at FROM comments WHERE orig_body IS NOT NULL;
