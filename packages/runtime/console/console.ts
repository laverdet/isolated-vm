// https://console.spec.whatwg.org/
import type { InspectOptions } from "@isolated-vm/runtime/util";
import { ArrayPush, ArraySplice, ErrorCaptureStackTrace, Map, MapDelete, MapGet, MapSet, MathFloor, NumberToFixed, ObjectAssign, ObjectCreate, ObjectDefineProperty, ReflectApply, String, StringIndexOf, StringPadStart, StringSlice, SymbolToStringTag } from "@isolated-vm/intrinsics";
import { format, inspect } from "@isolated-vm/runtime/util";
import { write } from "isolated-vm:capability/console";
import { steadyClockTime } from "isolated-vm:runtime";

/** The `console` namespace. Messages are formatted like nodejs and handed to the host. */
// https://console.spec.whatwg.org/#console-namespace
export interface Console {
	/** Logs `data` as an error when `condition` is falsy. Default: `false` */
	// https://console.spec.whatwg.org/#assert
	assert: (condition?: boolean, ...data: unknown[]) => void;
	/** Ends all groups. The host decides whether anything is cleared. */
	// https://console.spec.whatwg.org/#clear
	clear: () => void;
	/** Logs the number of times `label` has been counted. Default: `"default"` */
	// https://console.spec.whatwg.org/#count
	count: (label?: string) => void;
	/** Resets the count for `label`. Default: `"default"` */
	// https://console.spec.whatwg.org/#countreset
	countReset: (label?: string) => void;
	// https://console.spec.whatwg.org/#debug
	debug: (...data: unknown[]) => void;
	/** Logs `inspect(item, options)` */
	// https://console.spec.whatwg.org/#dir
	dir: (item?: unknown, options?: InspectOptions | null) => void;
	// https://console.spec.whatwg.org/#dirxml
	dirxml: (...data: unknown[]) => void;
	// https://console.spec.whatwg.org/#error
	error: (...data: unknown[]) => void;
	/** Logs `data`, then indents everything until the matching `groupEnd` */
	// https://console.spec.whatwg.org/#group
	group: (...data: unknown[]) => void;
	// https://console.spec.whatwg.org/#groupcollapsed
	groupCollapsed: (...data: unknown[]) => void;
	// https://console.spec.whatwg.org/#groupend
	groupEnd: () => void;
	// https://console.spec.whatwg.org/#info
	info: (...data: unknown[]) => void;
	// https://console.spec.whatwg.org/#log
	log: (...data: unknown[]) => void;
	/** Tabular display is unsupported, so this logs `tabularData` */
	// https://console.spec.whatwg.org/#table
	table: (tabularData?: unknown, properties?: readonly string[]) => void;
	/** Starts a timer. Default: `"default"` */
	// https://console.spec.whatwg.org/#time
	time: (label?: string) => void;
	/** Logs the timer's duration and stops it. Default: `"default"` */
	// https://console.spec.whatwg.org/#timeend
	timeEnd: (label?: string) => void;
	/** Logs the timer's duration followed by `data`. Default: `"default"` */
	// https://console.spec.whatwg.org/#timelog
	timeLog: (label?: string, ...data: unknown[]) => void;
	/** Logs `data` as an error, followed by the stack trace of the caller */
	// https://console.spec.whatwg.org/#trace
	trace: (...data: unknown[]) => void;
	// https://console.spec.whatwg.org/#warn
	warn: (...data: unknown[]) => void;
}

// https://console.spec.whatwg.org/#loglevel-severity
type Level = 0 | 1 | 2;
const logLevel: Level = 0;
const warnLevel: Level = 1;
const errorLevel: Level = 2;

const kSecond = 1000;
const kMinute = 60 * kSecond;
const kHour = 60 * kMinute;

let groupIndent = "";
const counts = new Map<string, number>();
const timers = new Map<string, number>();

function coerceLabel(label: unknown): string {
	// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
	return label === undefined ? "default" : `${label as string}`;
}

/** Indents every line of a multi-line message */
function indent(text: string) {
	let result = groupIndent;
	let position = 0;
	for (let ii = StringIndexOf(text, "\n"); ii !== -1; ii = StringIndexOf(text, "\n", position)) {
		result += StringSlice(text, position, ii + 1) + groupIndent;
		position = ii + 1;
	}
	return result + StringSlice(text, position);
}

// https://console.spec.whatwg.org/#printer
function printer(level: Level, text: string) {
	write(level, groupIndent === "" ? text : indent(text));
}

// https://console.spec.whatwg.org/#logger
function logger(level: Level, data: unknown[]) {
	if (data.length !== 0) {
		printer(level, ReflectApply(format, undefined, data));
	}
}

/** Same as nodejs: `1.234ms`, `1.234s`, `1:02.345 (m:ss.mmm)`, `1:02:03.456 (h:mm:ss.mmm)` */
function formatDuration(ms: number) {
	if (ms < kSecond) {
		return `${+NumberToFixed(ms, 3)}ms`;
	} else if (ms < kMinute) {
		return `${NumberToFixed(ms / kSecond, 3)}s`;
	}
	const hours = MathFloor(ms / kHour);
	const minutes = MathFloor(ms % kHour / kMinute);
	const seconds = StringPadStart(NumberToFixed(ms % kMinute / kSecond, 3), 6, "0");
	return hours === 0
		? `${minutes}:${seconds} (m:ss.mmm)`
		: `${hours}:${StringPadStart(`${minutes}`, 2, "0")}:${seconds} (h:mm:ss.mmm)`;
}

function timeLogImpl(name: string, label: unknown, data: unknown[]) {
	const key = coerceLabel(label);
	const start = MapGet(timers, key);
	if (start === undefined) {
		printer(warnLevel, `No such label '${key}' for console.${name}()`);
		return undefined;
	}
	const args: unknown[] = [ "%s: %s", key, formatDuration(steadyClockTime() - start) ];
	// eslint-disable-next-line @typescript-eslint/prefer-for-of -- `for-of` goes through the patchable array iterator
	for (let ii = 0; ii < data.length; ++ii) {
		ArrayPush(args, data[ii]);
	}
	logger(logLevel, args);
	return key;
}

function assert(condition?: boolean, ...data: unknown[]): void;
function assert(condition: unknown, ...data: unknown[]): void {
	if (condition) {
		return;
	}
	const message = "Assertion failed";
	if (data.length === 0) {
		ArrayPush(data, message);
	} else if (typeof data[0] === "string") {
		data[0] = `${message}: ${data[0]}`;
	} else {
		ArraySplice(data, 0, 0, message);
	}
	logger(errorLevel, data);
}

function clear(): void {
	groupIndent = "";
}

function count(label?: string): void;
function count(label: unknown): void {
	const key = coerceLabel(label);
	const next = (MapGet(counts, key) ?? 0) + 1;
	MapSet(counts, key, next);
	logger(logLevel, [ `${key}: ${next}` ]);
}

function countReset(label?: string): void;
function countReset(label: unknown): void {
	const key = coerceLabel(label);
	if (!MapDelete(counts, key)) {
		printer(warnLevel, `Count for '${key}' does not exist`);
	}
}

function debug(...data: unknown[]): void {
	logger(logLevel, data);
}

function dir(item?: unknown, options?: InspectOptions | null): void {
	printer(logLevel, inspect(item, options ?? undefined));
}

function dirxml(...data: unknown[]): void {
	logger(logLevel, data);
}

function error(...data: unknown[]): void {
	logger(errorLevel, data);
}

function group(...data: unknown[]): void {
	logger(logLevel, data);
	groupIndent += "  ";
}

function groupCollapsed(...data: unknown[]): void {
	group(...data);
}

function groupEnd(): void {
	groupIndent = StringSlice(groupIndent, 0, -2);
}

function info(...data: unknown[]): void {
	logger(logLevel, data);
}

function log(...data: unknown[]): void {
	logger(logLevel, data);
}

function table(tabularData?: unknown): void {
	logger(logLevel, [ tabularData ]);
}

function time(label?: string): void;
function time(label: unknown): void {
	const key = coerceLabel(label);
	if (MapGet(timers, key) === undefined) {
		MapSet(timers, key, steadyClockTime());
	} else {
		printer(warnLevel, `Label '${key}' already exists for console.time()`);
	}
}

function timeEnd(label?: string): void;
function timeEnd(label: unknown): void {
	const key = timeLogImpl("timeEnd", label, []);
	if (key !== undefined) {
		MapDelete(timers, key);
	}
}

function timeLog(label?: string, ...data: unknown[]): void;
function timeLog(label: unknown, ...data: unknown[]): void {
	timeLogImpl("timeLog", label, data);
}

function trace(...data: unknown[]): void {
	const stack: { name: string; message: string; stack?: unknown } = {
		name: "Trace",
		message: data.length === 0 ? "" : ReflectApply(format, undefined, data),
	};
	ErrorCaptureStackTrace(stack, trace);
	printer(errorLevel, String(stack.stack));
}

function warn(...data: unknown[]): void {
	logger(warnLevel, data);
}

/** The `console` namespace object, which `@isolated-vm/runtime/console/install` places on `globalThis` */
// "For historical web-compatibility reasons, the namespace object for console must have as its
// [[Prototype]] an empty object, created as if by ObjectCreate(%Object.prototype%)"
export const console: Console = ObjectAssign(ObjectCreate({}) as object, {
	assert, clear, count, countReset, debug, dir, dirxml, error, group, groupCollapsed,
	groupEnd, info, log, table, time, timeEnd, timeLog, trace, warn,
});
// https://webidl.spec.whatwg.org/#namespace-object
ObjectDefineProperty(console, SymbolToStringTag, { value: "console", configurable: true });
