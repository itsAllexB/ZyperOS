// Simple counted limits in D1: true when this key passed max in its window
export async function over(db, key, max, windowMs) {
  const w = Math.floor(Date.now() / windowMs);
  const r = await db.prepare("INSERT INTO hits (k, n, until) VALUES (?, 1, ?) ON CONFLICT(k) DO UPDATE SET n = n + 1 RETURNING n")
    .bind(`${key}:${w}`, (w + 1) * windowMs).first();
  return r.n > max;
}
