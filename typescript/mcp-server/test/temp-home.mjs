/**
 * A test's home directory. os.homedir() reads HOME on Linux and macOS but
 * USERPROFILE on Windows, where it ignores HOME. A suite that set only HOME
 * therefore used the developer's real ~/.turbotwin on Windows: it wrote its fake
 * login profiles there, and tt-login runs with the suite's fake client ids opened
 * WorkOS "Invalid client ID" pages in the browser. Set both, through these helpers.
 */
import { mkdtempSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { join } from 'node:path';

/** The env that makes `home` a child process's home on every OS. */
export const homeEnv = (home) => ({ HOME: home, USERPROFILE: home });

/** Make `home` this process's home. Throws at once if os.homedir() does not follow. */
export function useHome(home) {
  Object.assign(process.env, homeEnv(home));
  if (homedir() !== home) throw new Error(`os.homedir() is ${homedir()}, not the test home ${home}`);
  return home;
}

/** A fresh directory under the temp dir, made this process's home. */
export const tempHome = (prefix) => useHome(mkdtempSync(join(tmpdir(), prefix)));
