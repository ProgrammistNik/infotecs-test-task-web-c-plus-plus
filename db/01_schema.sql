DROP TABLE IF EXISTS journal;

CREATE TABLE journal (
    id          BIGSERIAL PRIMARY KEY,
    event_time  TIMESTAMPTZ NOT NULL,
    level       SMALLINT NOT NULL CHECK (level BETWEEN 0 AND 5),
    message     TEXT NOT NULL
);

CREATE INDEX journal_level_time_idx ON journal (level, event_time);
CREATE INDEX journal_time_idx ON journal (event_time);
