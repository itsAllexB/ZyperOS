-- Moderators from the Discord Moderator role; Helpful votes on comments;
-- pictures in comments; when an item's meaning was last indexed.
ALTER TABLE people ADD COLUMN is_mod INTEGER NOT NULL DEFAULT 0;
ALTER TABLE people ADD COLUMN mod_checked_at INTEGER;
CREATE TABLE comment_votes (
  comment_id INTEGER NOT NULL REFERENCES comments(id),
  person_id INTEGER NOT NULL REFERENCES people(id),
  PRIMARY KEY (comment_id, person_id)
);
CREATE INDEX comment_votes_person ON comment_votes(person_id);
ALTER TABLE media ADD COLUMN comment_id INTEGER REFERENCES comments(id);
ALTER TABLE requests ADD COLUMN vector_at INTEGER;
