-- How a bug's version was installed, and what a developer asked the reporter
-- for: the request waits for an answer until the reporter gives one.
ALTER TABLE requests ADD COLUMN installed TEXT;
ALTER TABLE requests ADD COLUMN asked TEXT;
ALTER TABLE requests ADD COLUMN asked_note TEXT;
ALTER TABLE requests ADD COLUMN asked_by INTEGER;
ALTER TABLE requests ADD COLUMN asked_at INTEGER;
ALTER TABLE requests ADD COLUMN asked_reminded INTEGER NOT NULL DEFAULT 0;
