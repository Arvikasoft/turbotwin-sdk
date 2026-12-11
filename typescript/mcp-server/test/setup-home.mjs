/**
 * Runs before every test file (vite.config.ts `test.setupFiles`). Each file starts
 * with a throwaway home that os.homedir() follows on every OS (temp-home.mjs), and
 * with BROWSER=none, so org-switch.ts prints a sign-in URL instead of opening it.
 * A file that needs its own home still sets one with tempHome or useHome.
 */
import { tempHome } from './temp-home.mjs';

process.env.BROWSER = 'none';
delete process.env.CLAUDE_CODE_SESSION_ID; // run from a Claude session as in CI: no session binding unless a test sets one
tempHome('tt-test-home-');
