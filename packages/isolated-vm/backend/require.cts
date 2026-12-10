/* eslint-disable @typescript-eslint/no-require-imports */
import os = require("node:os");
import process = require("node:process");
import host = require("#host_cjs");

// Override `RTLD_LOCAL` to `RTLD_GLOBAL`
const dlopen = (specifier: string): unknown => {
	const module = { exports: {} as unknown };
	const { RTLD_LAZY, RTLD_GLOBAL } = os.constants.dlopen;
	process.dlopen(module, require.resolve(specifier), RTLD_LAZY | RTLD_GLOBAL);
	return module.exports;
};

// All hosts enumerated to assist with bundlers. This file can be replaced with a condition.
module.exports = function(): unknown {
	// eslint-disable-next-line @typescript-eslint/switch-exhaustiveness-check
	switch (host) {
		case "darwin-arm64": return dlopen("@isolated-vm/experimental-darwin-arm64");
		case "linux-arm64-gnu": return dlopen("@isolated-vm/experimental-linux-arm64-gnu");
		case "linux-arm64-musl": return dlopen("@isolated-vm/experimental-linux-arm64-musl");
		case "linux-x64-musl": return dlopen("@isolated-vm/experimental-linux-x64-musl");
		case "linux-x64-gnu": return dlopen("@isolated-vm/experimental-linux-x64-gnu");
		case "win32-x64": return dlopen("@isolated-vm/experimental-win32-x64");
		case "win32-arm64":
		default: throw new Error(`Unsupported platform: ${host}`);
	}
}();
