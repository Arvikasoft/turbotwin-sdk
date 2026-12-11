/**
 * Opt-in codepage table for legacy .xls (BIFF2–5) files saved in a non-1252
 * codepage (Cyrillic, Greek, CJK, …). Without it their text decodes as
 * Latin-1 mojibake. Node entry points that parse user files import it once,
 * for its side effect:
 *
 *   import '@turbotwin/import-core/dist/xlsx-codepages.js';
 *
 * Kept out of the barrel on purpose: the table is ~470 KB, and a browser
 * bundle keeps everything it imports. xlsx 0.18 loaded it by itself under
 * Node (Node resolved its CommonJS build); 0.20's ESM build, which Node ESM
 * and esbuild now resolve, leaves it to the caller.
 */
import { set_cptable } from 'xlsx';
import * as cptable from 'xlsx/dist/cpexcel.full.mjs';

set_cptable(cptable);
