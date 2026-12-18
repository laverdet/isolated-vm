/* eslint-disable @typescript-eslint/no-require-imports */
import backend = require("#backend_cjs");

// Exports must be enumerated because this imports from the native module which cannot declare ESM
// exports.
const { Agent, Capability, Module, NativeModule, Realm, Script, SnapshotCreator, steadyClockTime } = backend;
module.exports = { Agent, Capability, Module, NativeModule, Realm, Script, SnapshotCreator, steadyClockTime };
