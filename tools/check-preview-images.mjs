// Local macOS preview runs a fresh --self-test in an isolated directory.
// Apply the same full pixel checks as the native report, without the separate
// pack-test or dist/ inputs of the CI entry point.
import assert from 'node:assert/strict';
import { join } from 'node:path';
import {
  checkAdoptionImages, checkBubbleImages, checkChainImages, checkCompanionImages,
  checkDesktopImages, checkLedgeImages, checkManagementImages, checkPlayImages, checkRoamImages,
} from './check-native-report.mjs';

assert.equal(process.argv.length, 3, 'expected self-test output directory');
checkAdoptionImages(join(process.argv[2], 'adoption'));
checkPlayImages(join(process.argv[2], 'play'));
checkRoamImages(join(process.argv[2], 'roam'));
checkLedgeImages(join(process.argv[2], 'ledge'));
checkChainImages(join(process.argv[2], 'chain'), true);
checkBubbleImages(join(process.argv[2], 'bubble'), true);
checkCompanionImages(join(process.argv[2], 'companion'), true);
checkManagementImages(join(process.argv[2], 'management'), true);
checkDesktopImages(join(process.argv[2], 'desktop'));
