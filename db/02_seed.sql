WITH const AS (
    SELECT
        ARRAY['DEBUG', 'INFO', 'NOTICE', 'WARNING', 'ERROR', 'CRITICAL']::text[] AS level_names,
        ARRAY[
            'Connection established',
            'Request processed successfully',
            'Timeout while waiting for response',
            'Disk usage threshold exceeded',
            'Unhandled exception caught',
            'Configuration reloaded',
            'Cache miss for key',
            'User authentication failed',
            'Scheduled task completed',
            'Memory allocation failed'
        ]::text[] AS messages
),
generated AS (
    SELECT
        g,
        NOW() - (g || ' seconds')::interval AS event_time,
        (floor(random() * 6))::smallint AS lvl
    FROM generate_series(1, 1000000) AS g
)
INSERT INTO journal (event_time, level, message)
SELECT
    generated.event_time,
    generated.lvl,
    '[' || const.level_names[generated.lvl + 1] || '] ' ||
        const.messages[1 + (generated.g % array_length(const.messages, 1))] ||
        ' (event #' || generated.g || ')'
FROM generated
CROSS JOIN const;

ANALYZE journal;
