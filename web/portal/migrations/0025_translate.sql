-- Text in another language is kept in English, its original beside it.
-- lang: NULL not checked yet, 'en' English, '?' could not tell, else the
-- ISO 639-1 code of the original (orig_* hold its words)
ALTER TABLE requests ADD COLUMN lang TEXT;
ALTER TABLE requests ADD COLUMN orig_title TEXT;
ALTER TABLE requests ADD COLUMN orig_body TEXT;
ALTER TABLE comments ADD COLUMN lang TEXT;
ALTER TABLE comments ADD COLUMN orig_body TEXT;
CREATE INDEX requests_lang ON requests (lang) WHERE lang IS NULL;
CREATE INDEX comments_lang ON comments (lang) WHERE lang IS NULL;
