/* eslint-disable @typescript-eslint/no-extraneous-class, no-new-wrappers, no-sparse-arrays, symbol-description -- Formatting targets */
import type { InspectOptions } from "node:util";
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { format, inspect, types } from "node:util";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const options = {
	packages: import.meta,
	install: `
		import "@isolated-vm/intrinsics/install";
		import { format, inspect } from "@isolated-vm/runtime/util";
		globalThis.formatInRealm = format;
		globalThis.inspectInRealm = inspect;`,
};

declare const formatInRealm: typeof format;
declare const inspectInRealm: typeof inspect;

// The factories below run in both nodejs and the realm. Functions don't transfer, so each reaches
// the realm as source text and must be self-contained.

// Only run comparison on matching implementation (nodejs 26+)
const marksProxies = { skip: inspect(new Proxy({}, {})) !== "Proxy({})" };

/** Values which should format the same way in nodejs and the realm */
function makeExpressions(): (() => unknown)[] {
	const custom = Symbol.for("nodejs.util.inspect.custom");
	return [
		// Primitives
		() => undefined, () => null, () => true, () => 1, () => -0, () => NaN, () => -Infinity, () => 1.5e300, () => 123n,
		() => Symbol("sym"), () => Symbol(),
		() => "string", () => "it's", () => "'\"", () => "'\"`", () => "\n\t\x00\x7f\\", () => "\ud83d", () => "😀",
		() => "a".repeat(20000),
		() => "long line\n".repeat(10),
		// Objects
		() => ({}), () => ({ a: 1, b: "two", c: [ 3 ] }), () => ({ "a-b": 1, _c: 2, 1: 3, [Symbol("s")]: 4, __proto__: { d: 5 } }),
		() => ({ a: { b: { c: { d: 1 } } } }), () => Object.create(null) as object, () => Object.assign(Object.create(null) as object, { a: 1 }),
		() => new class Foo { a = 1; }(), () => new class Foo {}(), () => new class Foo { [Symbol.toStringTag] = "Bar"; }(),
		() => Object.assign(Object.create({ [Symbol.toStringTag]: "Bar" }) as object, { a: 1 }),
		() => ({ [Symbol.toStringTag]: "Tag" }), () => Object.defineProperty({}, Symbol.toStringTag, { value: "Hidden" }),
		() => ({ get a() { return 1; }, set b(value: unknown) {}, get c() { return 1; }, set c(value: unknown) {} }),
		() => Array.from({ length: 30 }, (_, ii) => ({ key: ii })),
		() => Object.fromEntries(Array.from({ length: 30 }, (_, ii) => [ `key${ii}`, "value" ])),
		// Arrays
		() => [], () => [ 1, 2, 3 ], () => [ , 1, , , 2, , ], () => Object.assign([ 1 ], { extra: true }), () => new Array<unknown>(5),
		() => Array.from({ length: 200 }, (_, ii) => ii), () => Array.from({ length: 30 }, (_, ii) => `item${ii}`),
		() => Object.assign([], { length: 2 ** 32 - 1, 5: "five" }), () => [ [ [ [ 1 ] ] ] ],
		() => Reflect.construct(class MyArray extends Array {}, [ 1, 2 ]) as object,
		// Circular
		() => {
			const a: { b: Record<string, unknown>; self?: unknown } = { b: {} };
			a.b.a = a;
			a.self = a;
			return a;
		},
		() => {
			const a: unknown[] = [ 1 ];
			a.push(a);
			return a;
		},
		() => {
			const a: Record<string, unknown> = {};
			const b = { a };
			a.b = b;
			return [ a, b ];
		},
		// Functions
		() => function named() {}, () => () => {}, () => async function asyncNamed() {}, () => function *gen() {}, () => async function *agen() {},
		() => class A {}, () => class B extends Array {}, () => class {}, () => Object.assign(function f() {}, { prop: 1 }),
		() => Object.setPrototypeOf(function nullProto() {}, null) as object,
		// Built-ins
		() => new Date(0), () => new Date(NaN), () => /re/gi, () => Object.assign(/x/, { extra: 1 }),
		() => new Map<unknown, unknown>([ [ "a", 1 ], [ { b: 2 }, [ 3 ] ] ]), () => new Map(), () => new Set([ 1, "two", [ 3 ] ]), () => new Set(),
		() => new WeakMap(), () => new WeakSet(), () => new Map([ [ 1, 2 ] ]).entries(), () => new Map([ [ 1, 2 ] ]).keys(),
		() => new Set([ 1, 2 ]).values(),
		() => new Uint8Array([ 1, 2, 3 ]), () => new Float64Array(2), () => new BigInt64Array([ 1n ]), () => new Uint8Array(200),
		() => new ArrayBuffer(4), () => new Uint8Array([ 1, 2, 255 ]).buffer, () => new ArrayBuffer(200),
		() => new Number(1), () => new String("abc"), () => Object.assign(new String("ab"), { x: 1 }), () => new Boolean(false),
		() => Object(1n) as object, () => Object(Symbol("boxed")) as object,
		// Proxies
		() => new Proxy({ a: 1 }, {}), () => new Proxy([ 1, 2 ], { get() { throw new Error("trap"); } }),
		() => [ new Proxy(function f() {}, {}) ], () => new Proxy(new Proxy({}, {}), {}),
		() => {
			const { proxy, revoke } = Proxy.revocable({}, {});
			revoke();
			return proxy;
		},
		() => ({ [custom]() { return "custom"; } }),
		() => ({ a: { [custom]() { return { replaced: true }; } } }),
		() => globalThis.Math,
		// Errors, with a fixed stack
		() => Object.assign(new Error("boom"), { stack: "Error: boom\n    at f (a.js:1:1)" }),
		() => Object.assign(new TypeError("boom"), { stack: "TypeError: boom\n    at f (a.js:1:1)", code: "E_CODE" }),
		() => ({ nested: { error: Object.assign(new RangeError("boom"), { stack: "RangeError: boom\n    at f (a.js:1:1)" }) } }),
		() => Object.assign(
			new Error("outer", { cause: Object.assign(new Error("inner"), { stack: "Error: inner\n    at g (b.js:1:1)" }) }),
			{ stack: "Error: outer\n    at f (a.js:1:1)" },
		),
		() => Object.assign(new Error("no frames"), { stack: "Error: no frames" }),
		() => [ Object.assign(new Error("in array"), { stack: "Error: in array" }) ],
		// Layout
		() => ({ text: "multiple\nlines\nof\ntext which is long enough to be split" }),
		() => [ "short", "strings", "which", "are", "grouped", "into", "columns", "when", "there", "are", "many" ],
		() => Array.from({ length: 26 }, (_, ii) => "x".repeat(ii % 7)),
		() => ({ a: [ { b: { c: new Map([ [ "d", { e: 1 } ] ]) } } ] }),
		() => ({ a: 1, b: { c: 2, d: { e: 3, f: { g: 4 } } }, h: [ 1, [ 2, [ 3, [ 4 ] ] ] ] }),
		() => ({ key: "value".repeat(20), other: [ "value".repeat(10), "value".repeat(10) ] }),
	];
}

/** Argument lists for `format` */
function makeFormatExpressions(): (() => unknown[])[] {
	return [
		() => [ "plain" ], () => [ "a", "b", 1, { c: 2 } ], () => [ 1, "a" ],
		() => [ "%s|%s|%s|%s|%s", "str", 1, -0, 2n, Symbol("s") ], () => [ "%s", { a: { b: 1 } } ], () => [ "%s", null ],
		() => [ "%d|%d|%d|%d", 1.5, "42", 3n, Symbol("s") ], () => [ "%i|%i", 1.9, "42.5" ], () => [ "%f|%f", "1.5", "x" ],
		() => [ "%j", { a: [ 1 ] } ],
		() => {
			const a: Record<string, unknown> = {};
			a.a = a;
			return [ "%j", a ];
		},
		() => [ "%o", { a: { b: { c: { d: { e: 1 } } } } } ], () => [ "%O", { a: { b: { c: { d: 1 } } } } ],
		() => [ "%c%s", "color: red", "text" ], () => [ "100%% %s", "done" ], () => [ "%s %s", "one" ], () => [ "%x %s", "one", "two" ],
		() => [ "%s", "a", "extra", { b: 1 } ], () => [ "%%", 1 ], () => [ "trailing %" ],
	];
}

/** Values formatted with options other than the defaults */
function makeExpressionsWithOptions(): (readonly [ () => unknown, InspectOptions ])[] {
	return [
		[ () => ({ a: { b: { c: { d: { e: 1 } } } } }), { depth: Infinity } ],
		[ () => ({ a: { b: { c: { d: { e: 1 } } } } }), { depth: null } ],
		[ () => ({ a: { b: {} } }), { depth: 0 } ],
		[ () => Array.from({ length: 10 }, (_, ii) => ii), { maxArrayLength: 3 } ],
		[ () => new Set([ 1, 2, 3 ]), { maxArrayLength: 1 } ],
		[ () => new Map([ [ 1, 2 ], [ 3, 4 ] ]), { maxArrayLength: 1 } ],
		[ () => new Uint8Array(10), { maxArrayLength: 2 } ],
		[ () => [ , , 1, , ], { maxArrayLength: 2 } ],
		[ () => "abcdef", { maxStringLength: 2 } ],
		[ () => ({ a: 1, b: 2, c: 3 }), { breakLength: 10 } ],
		[ () => ({ a: { b: { c: {} } } }), { compact: 1 } ],
	];
}

await test("inspect", marksProxies, async () => {
	await using vm = await TestAgent.create(options);
	const results = await vm.unsafeScript((source: string) => {
		// eslint-disable-next-line no-eval -- The factory arrives as text
		const makeExpressions = (0, eval)(`(${source})`) as () => (() => unknown)[];
		return makeExpressions().map(expression => [
			inspectInRealm(expression()),
			inspectInRealm(expression(), { colors: true }),
			inspectInRealm(expression(), { depth: 0, breakLength: 40, compact: 1 }),
		]);
	}, String(makeExpressions));
	const expressions = makeExpressions();
	const failures: string[] = [];
	for (let ii = 0; ii < expressions.length; ++ii) {
		const expression = expressions[ii]!;
		const expected = [
			inspect(expression()),
			// nodejs highlights regular expression syntax
			types.isRegExp(expression()) ? results[ii]![1] : inspect(expression(), { colors: true }),
			inspect(expression(), { depth: 0, breakLength: 40, compact: 1 }),
		];
		for (let jj = 0; jj < expected.length; ++jj) {
			if (results[ii]![jj] !== expected[jj]) {
				failures.push(`${String(expression)}\n  actual:   ${JSON.stringify(results[ii]![jj])}\n  expected: ${JSON.stringify(expected[jj])}`);
			}
		}
	}
	assert.equal(failures.join("\n"), "");
});

await test("inspect: format", async () => {
	await using vm = await TestAgent.create(options);
	const results = await vm.unsafeScript((source: string) => {
		// eslint-disable-next-line no-eval -- The factory arrives as text
		const makeFormatExpressions = (0, eval)(`(${source})`) as () => (() => unknown[])[];
		return makeFormatExpressions().map(expression => formatInRealm(...expression()));
	}, String(makeFormatExpressions));
	const expected = makeFormatExpressions().map(expression => format(...expression()));
	assert.deepEqual(results, expected);
});

await test("inspect: promises", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		const rejected = Promise.reject(new RangeError("no"));
		rejected.catch(() => {});
		assert.equal(inspectInRealm(Promise.resolve(1)), "Promise { 1 }");
		assert.equal(inspectInRealm(Promise.resolve({ a: [ 1 ] })), "Promise { { a: [ 1 ] } }");
		assert.equal(inspectInRealm(new Promise(() => {})), "Promise { <pending> }");
		assert.ok(/^Promise \{\n {2}<rejected> RangeError: no\n {6}at /u.test(inspectInRealm(rejected)));
		assert.equal(inspectInRealm(Object.assign(Promise.resolve(), { a: 1 })), "Promise { undefined, a: 1 }");
	});
});

await test("inspect: errors", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		assert.ok(/^TypeError: boom\n {4}at /u.test(inspectInRealm(new TypeError("boom"))));
		assert.ok(/^\{\n {2}error: Error: boom\n {6}at /u.test(inspectInRealm({ error: new Error("boom") })));
		const error = new Error("boom");
		Object.defineProperty(error, "stack", { value: undefined });
		assert.equal(inspectInRealm(error), "[Error: boom]");
		class CustomError extends Error {}
		Object.defineProperty(CustomError.prototype, "name", { value: "CustomError" });
		const custom = new CustomError("message");
		Object.defineProperty(custom, "stack", { value: 1 });
		assert.equal(inspectInRealm(custom), "[CustomError: message]");
	});
});

await test("inspect: no user code", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		const value = {
			array: [ 1, "two", 3n, Symbol("four") ],
			date: new Date(0),
			map: new Map([ [ "key", new Set([ 1 ]) ] ]),
			proxy: new Proxy({ target: true }, new Proxy({}, { get() { throw new Error("trap"); } })),
			regexp: /re/gu,
			get getter() { throw new Error("getter"); },
		};
		const expected = inspectInRealm(value);
		assert.equal(expected,
			"{\n" +
			"  array: [ 1, 'two', 3n, Symbol(four) ],\n" +
			"  date: 1970-01-01T00:00:00.000Z,\n" +
			"  map: Map(1) { 'key' => Set(1) { 1 } },\n" +
			"  proxy: Proxy({ target: true }),\n" +
			"  regexp: /re/gu,\n" +
			"  getter: [Getter]\n" +
			"}");
		const poison = () => { throw new Error("poisoned"); };
		const prototypes = [
			Array.prototype, Map.prototype, Set.prototype, Object.prototype, String.prototype,
			Number.prototype, Symbol.prototype, Date.prototype, RegExp.prototype, Function.prototype,
		];
		// Collected up front, since the array iterator is poisoned too
		const methods = prototypes.flatMap(prototype => Reflect.ownKeys(prototype)
			.filter(key => {
				const descriptor = Reflect.getOwnPropertyDescriptor(prototype, key);
				return key !== "constructor" && descriptor?.configurable === true && typeof descriptor.value === "function";
			})
			.map(key => [ prototype, key ] as const));
		const defineProperty = Object.defineProperty;
		const length = methods.length;
		for (let ii = 0; ii < length; ++ii) {
			defineProperty(methods[ii]![0], methods[ii]![1], { value: poison });
		}
		defineProperty(Object.prototype, "value", { __proto__: null, get: poison } as PropertyDescriptor);
		defineProperty(Object.prototype, "get", { __proto__: null, get: poison } as PropertyDescriptor);
		Object.getOwnPropertyDescriptor = poison;
		Reflect.ownKeys = poison;
		Array.isArray = poison as never;
		const actual = inspectInRealm(value);
		if (actual !== expected) {
			// eslint-disable-next-line @typescript-eslint/only-throw-error
			throw actual;
		}
	});
});

await test("inspect: stack overflow", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		let list: object = {};
		for (let ii = 0; ii < 100_000; ++ii) {
			list = { next: list };
		}
		const message = "[Object: Inspection interrupted prematurely. Maximum call stack size exceeded.]";
		assert.ok(inspectInRealm(list, { depth: Infinity }).includes(message));
	});
});

await test("inspect: options", async () => {
	await using vm = await TestAgent.create(options);
	const results = await vm.unsafeScript((source: string) => {
		// eslint-disable-next-line no-eval -- The factory arrives as text
		const makeExpressionsWithOptions = (0, eval)(`(${source})`) as () => (readonly [ () => unknown, object ])[];
		return makeExpressionsWithOptions().map(([ expression, options ]) => inspectInRealm(expression(), options));
	}, String(makeExpressionsWithOptions));
	const expected = makeExpressionsWithOptions().map(([ expression, options ]) => inspect(expression(), options));
	assert.deepEqual(results, expected);
});
