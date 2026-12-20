-- From the try-out walk-through: maintainers hide a comment; logs beside pictures.
ALTER TABLE comments ADD COLUMN hidden INTEGER NOT NULL DEFAULT 0;
ALTER TABLE media ADD COLUMN kind TEXT NOT NULL DEFAULT 'picture';
ALTER TABLE media ADD COLUMN name TEXT;
