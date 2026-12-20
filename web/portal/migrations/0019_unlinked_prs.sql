-- Pull requests from outside with no Board item ("Fixes zyperos.com/board/N"),
-- for the review queue to link or make an item from; and the links a
-- maintainer made there (prs.manual), which a later edit of the description
-- keeps
CREATE TABLE unlinked_prs (
  number INTEGER PRIMARY KEY,
  title TEXT NOT NULL,
  url TEXT NOT NULL,
  author_id TEXT NOT NULL,
  author_login TEXT NOT NULL,
  state TEXT NOT NULL CHECK (state IN ('open', 'draft', 'merged')),
  merge_sha TEXT,
  merged_at INTEGER,
  created_at INTEGER NOT NULL,
  dismissed INTEGER NOT NULL DEFAULT 0
);
ALTER TABLE prs ADD COLUMN manual INTEGER NOT NULL DEFAULT 0;
