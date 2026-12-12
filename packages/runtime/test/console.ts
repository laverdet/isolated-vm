import type { TestAgentOptions } from "@isolated-vm/experimental/test/fixtures";
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { format } from "node:util";
import { Capability } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

type Message = [ level: 0 | 1 | 2, text: string ];

/** The realm's console delivers its messages into `messages` */
function optionsFor(messages: Message[]): TestAgentOptions {
	return {
		packages: import.meta,
		install: 'import "@isolated-vm/runtime/console/install";',
		capabilities: {
			"isolated-vm:capability/console": {
				write: Capability.void((level: unknown, text: unknown) => {
					messages.push([ level as 0 | 1 | 2, text as string ]);
				}),
			},
		},
	};
}

await test("console: streams and formatting", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		console.log("log", 1, { a: 1 }, [ 2 ]);
		console.info("%s is %d%%", "progress", 50);
		console.debug("debug");
		console.dirxml("dirxml");
		console.warn(new Error("warn").message);
		console.error("error %O", { deep: { deeper: { deepest: [ 1 ] } } });
		console.log();
		console.table([ 1, 2 ]);
	});
	assert.deepEqual(messages, [
		[ 0, "log 1 { a: 1 } [ 2 ]" ],
		[ 0, "progress is 50%" ],
		[ 0, "debug" ],
		[ 0, "dirxml" ],
		[ 1, "warn" ],
		[ 2, format("error %O", { deep: { deeper: { deepest: [ 1 ] } } }) ],
		[ 0, "[ 1, 2 ]" ],
	]);
});

await test("console: namespace", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		const descriptor = Object.getOwnPropertyDescriptor(globalThis, "console")!;
		assert.deepEqual([ descriptor.writable, descriptor.enumerable, descriptor.configurable ], [ true, false, true ]);
		assert.equal(Object.prototype.toString.call(console), "[object console]");
		const prototype = Object.getPrototypeOf(console) as object;
		assert.equal(Reflect.ownKeys(prototype).length, 0);
		assert.equal(Object.getPrototypeOf(prototype), Object.prototype);
		assert.deepEqual(Object.keys(console), [
			"assert", "clear", "count", "countReset", "debug", "dir", "dirxml", "error", "group", "groupCollapsed",
			"groupEnd", "info", "log", "table", "time", "timeEnd", "timeLog", "trace", "warn",
		]);
		// Namespace members don't need a receiver
		const { log } = console;
		log("detached");
	});
	assert.deepEqual(messages, [ [ 0, "detached" ] ]);
});

await test("console: assert", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		// `lib.dom` types the condition as `boolean`, but it is `ToBoolean`
		const assertAny = console.assert as (condition: unknown, ...data: unknown[]) => void;
		console.assert(true, "silent");
		assertAny(1);
		console.assert(false);
		assertAny(0, "%s failed", "this");
		assertAny(null, { a: 1 }, "two");
	});
	assert.deepEqual(messages, [
		[ 2, "Assertion failed" ],
		[ 2, "Assertion failed: this failed" ],
		[ 2, "Assertion failed { a: 1 } two" ],
	]);
});

await test("console: groups", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		console.group("outer");
		console.log("one\ntwo");
		console.groupCollapsed();
		console.error({ a: { b: 1 } });
		console.groupEnd();
		console.groupEnd();
		console.groupEnd();
		console.log("done");
		console.group("cleared");
		console.clear();
		console.log("clear");
	});
	assert.deepEqual(messages, [
		[ 0, "outer" ],
		[ 0, "  one\n  two" ],
		[ 2, "    { a: { b: 1 } }" ],
		[ 0, "done" ],
		[ 0, "cleared" ],
		[ 0, "clear" ],
	]);
});

await test("console: count", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		console.count();
		console.count("%s");
		console.count();
		console.countReset();
		console.count(undefined);
		console.countReset("missing");
		assert.throws(() => { console.count(Symbol("label") as never); }, TypeError);
	});
	assert.deepEqual(messages, [
		[ 0, "default: 1" ],
		[ 0, "%s: 1" ],
		[ 0, "default: 2" ],
		[ 0, "default: 1" ],
		[ 1, "Count for 'missing' does not exist" ],
	]);
});

await test("console: time", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		console.time();
		console.time("label");
		console.time("label");
		console.timeLog("label", "extra", { a: 1 });
		console.timeEnd("label");
		console.timeEnd("label");
		console.timeEnd();
		console.timeLog("missing");
	});
	assert.deepEqual(messages.map(([ level, text ]) => [ level, text.replace(/\d+(?:\.\d+)?ms/, "<duration>") ]), [
		[ 1, "Label 'label' already exists for console.time()" ],
		[ 0, "label: <duration> extra { a: 1 }" ],
		[ 0, "label: <duration>" ],
		[ 1, "No such label 'label' for console.timeEnd()" ],
		[ 0, "default: <duration>" ],
		[ 1, "No such label 'missing' for console.timeLog()" ],
	]);
});

await test("console: trace", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		function caller() {
			console.trace("hello %s", "world");
		}
		caller();
		console.trace();
	});
	assert.equal(messages.length, 2);
	const [ labelled, bare ] = messages as [ Message, Message ];
	assert.equal(labelled[0], 2);
	const [ header, frame ] = labelled[1].split("\n");
	assert.equal(header, "Trace: hello world");
	assert.match(frame!, /^ {4}at caller /);
	assert.match(bare[1], /^Trace\n {4}at /);
});

await test("console: dir", async () => {
	const messages: Message[] = [];
	await using vm = await TestAgent.create(optionsFor(messages));
	await vm.unsafeModule(() => {
		console.dir("%s string");
		console.dir({ a: { b: { c: {} } } }, { depth: 0 });
		console.dir({ a: { b: { c: {} } } }, null);
	});
	assert.deepEqual(messages, [
		[ 0, "'%s string'" ],
		[ 0, "{ a: [Object] }" ],
		[ 0, "{ a: { b: { c: {} } } }" ],
	]);
});
