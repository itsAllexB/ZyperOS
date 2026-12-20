-- #mod-log hears of a waiting post or outside pull request only after an
-- hour in which no moderator opened the review page: when it was told
ALTER TABLE requests ADD COLUMN review_told_at INTEGER;
ALTER TABLE unlinked_prs ADD COLUMN told_at INTEGER;
