-- A vote that came from the old Discord and GitHub threads (pending_interest)
-- keeps counting when its person signs in, as it counted while it waited,
-- even before a new account's own votes count
ALTER TABLE votes ADD COLUMN imported INTEGER NOT NULL DEFAULT 0;
