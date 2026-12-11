/**
 * Working memory - session-scoped, in-memory only
 * Not persisted to SpacetimeDB
 */
export class WorkingMemory {
  private items: Map<string, { value: unknown; expiresAt?: number }> = new Map();

  set(key: string, value: unknown, options?: { ttlMs?: number }) {
    this.items.set(key, {
      value,
      expiresAt: options?.ttlMs ? Date.now() + options.ttlMs : undefined,
    });
  }

  get<T>(key: string): T | undefined {
    const item = this.items.get(key);
    if (!item) return undefined;
    if (item.expiresAt && Date.now() > item.expiresAt) {
      this.items.delete(key);
      return undefined;
    }
    return item.value as T;
  }

  clear() {
    this.items.clear();
  }
}
