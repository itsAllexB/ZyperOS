-- A reporter takes down their own request: at once when it is theirs alone
-- (taken_down_from keeps the step, to open it again), or as an ask a
-- maintainer decides when others share it.
ALTER TABLE requests ADD COLUMN taken_down_from TEXT;
ALTER TABLE requests ADD COLUMN close_ask TEXT;
ALTER TABLE requests ADD COLUMN close_ask_note TEXT;
ALTER TABLE requests ADD COLUMN close_ask_at INTEGER;
