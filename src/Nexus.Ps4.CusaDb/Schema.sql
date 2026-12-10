PRAGMA foreign_keys = ON;
CREATE TABLE IF NOT EXISTS schema_version (version INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS games (
  id INTEGER PRIMARY KEY,
  title TEXT NOT NULL,
  description TEXT, genre TEXT, release_year INTEGER, cover_path TEXT
);
CREATE TABLE IF NOT EXISTS editions (
  id INTEGER PRIMARY KEY,
  game_id INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,
  cusa TEXT NOT NULL UNIQUE,
  region INTEGER NOT NULL DEFAULT 0,
  platform TEXT NOT NULL DEFAULT 'PS4',
  content_id TEXT, size_bytes INTEGER, source TEXT
);
CREATE INDEX IF NOT EXISTS ix_editions_game ON editions(game_id);
CREATE TABLE IF NOT EXISTS language_facts (
  id INTEGER PRIMARY KEY,
  edition_id INTEGER NOT NULL REFERENCES editions(id) ON DELETE CASCADE,
  language TEXT NOT NULL,
  aspect INTEGER NOT NULL,
  present INTEGER NOT NULL,
  source_id TEXT NOT NULL,
  trust INTEGER NOT NULL,
  observed_at TEXT NOT NULL,
  note TEXT,
  UNIQUE(edition_id, language, aspect, source_id)
);
-- Кэш вычисленных статусов, чтобы фильтры по RU работали в SQL.
CREATE TABLE IF NOT EXISTS language_status (
  edition_id INTEGER NOT NULL REFERENCES editions(id) ON DELETE CASCADE,
  language TEXT NOT NULL, aspect INTEGER NOT NULL, status INTEGER NOT NULL,
  PRIMARY KEY(edition_id, language, aspect)
);
CREATE VIRTUAL TABLE IF NOT EXISTS games_fts USING fts5(title, content='games', content_rowid='id', tokenize='unicode61');
CREATE TRIGGER IF NOT EXISTS games_ai AFTER INSERT ON games BEGIN
  INSERT INTO games_fts(rowid, title) VALUES (new.id, new.title); END;
CREATE TRIGGER IF NOT EXISTS games_ad AFTER DELETE ON games BEGIN
  INSERT INTO games_fts(games_fts, rowid, title) VALUES ('delete', old.id, old.title); END;
CREATE TRIGGER IF NOT EXISTS games_au AFTER UPDATE ON games BEGIN
  INSERT INTO games_fts(games_fts, rowid, title) VALUES ('delete', old.id, old.title);
  INSERT INTO games_fts(rowid, title) VALUES (new.id, new.title); END;
