#!/usr/bin/env node
// @ts-check
import process from "node:process";

const usage = `usage: auto_js <command> [options]

commands:
  cmake-include   print the directory to use as CMAKE_MODULE_PATH
  prepublish      publish per-platform binary packages from build artifacts
`;

const [ command, ...args ] = process.argv.slice(2);
switch (command) {
	case "cmake-include":
		process.stdout.write(new URL("../cmake/", import.meta.url).pathname);
		break;

	case "prepublish": {
		const { prepublish } = await import("./prepublish.mjs");
		try {
			await prepublish(args);
		} catch (error) {
			process.stderr.write(`auto_js: ${error instanceof Error ? error.message : String(error)}\n`);
			process.exitCode = 1;
		}
		break;
	}

	case undefined:
	case "-h":
	case "--help":
		process.stdout.write(usage);
		break;

	default:
		process.stderr.write(`auto_js: unknown command '${command}'\n\n${usage}`);
		process.exitCode = 1;
}
