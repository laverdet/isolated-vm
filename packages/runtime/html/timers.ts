// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#dom-settimeout-dev
import type { Comparator } from "@isolated-vm/runtime/utility/comparator";
import { ArrayShift, ArraySplice, FunctionConstructor, MapConstructor, MapDelete, MapGet, MapSet, Number_MAX_SAFE_INTEGER, StringConstructor } from "@isolated-vm/intrinsics";
import { reportException } from "@isolated-vm/runtime/html/exception";
import { arrayLowerBound } from "@isolated-vm/runtime/utility/algorithm";
import { makeMicrotaskDebounce } from "@isolated-vm/runtime/utility/microtask";
import { coerceLong } from "@isolated-vm/runtime/webidl";
import { initialize, schedule } from "isolated-vm:capability/timers";
import { Reference, steadyClockTime } from "isolated-vm:runtime";

interface Timer {
	readonly callback: () => void;
	readonly id: number;
	sequence: number;
	timeout: number;
}

interface OneShotTimer extends Timer {
	readonly interval: undefined;
}

interface RepeatTimer extends Timer {
	readonly interval: number;
}

type AnyTimer = OneShotTimer | RepeatTimer;

let didInitialize = false;
let nextTimeout = Number_MAX_SAFE_INTEGER;
let nextId = 0;
let nextSequence = 0;
// Time the host has skipped ahead by passing `now` to `runTimers`
let skippedTime = 0;

const timersById = new MapConstructor<number, AnyTimer>();
/** Sorted (ascending) list of timers by absolute timeout point, then insertion order. */
const timersByTime: AnyTimer[] = [];

const timerComparator: Comparator<Timer> = (left, right) => (left.timeout - right.timeout) || (left.sequence - right.sequence);

/** Accepts a timeout handler & arguments from the developer and returns a plain callback */
function coerceHandler(codeStringOrFunction: unknown, ...args: unknown[]): () => void {
	if (typeof codeStringOrFunction === "function") {
		if (args.length === 0) {
			return codeStringOrFunction as () => void;
		} else {
			// eslint-disable-next-line @typescript-eslint/no-unsafe-return, @typescript-eslint/no-unsafe-call
			return () => codeStringOrFunction(...args);
		}
	} else {
		const string = StringConstructor(codeStringOrFunction);
		return () => {
			const callback = new FunctionConstructor(string);
			// eslint-disable-next-line @typescript-eslint/no-unsafe-call
			callback();
		};
	}
}

// `long timeout`, then negative delays are 0
function coerceInterval(delay: unknown) {
	const delayNumber = coerceLong(delay);
	return delayNumber < 0 ? 0 : delayNumber;
}

function currentTime() {
	return steadyClockTime() + skippedTime;
}

function timerLowerBound(timer: Timer) {
	return arrayLowerBound(timersByTime, timer, timerComparator);
}

function insertTimer(timer: AnyTimer, duration: number) {
	timer.sequence = nextSequence++;
	timer.timeout = currentTime() + duration;
	ArraySplice(timersByTime, timerLowerBound(timer), 0, timer);
	scheduleTimer(timer);
}

// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#timer-initialisation-steps
function initializeTimer(callback: Timer["callback"], duration: number, repeat: boolean) {
	if (!didInitialize) {
		initialize(new Reference(runTimers));
		didInitialize = true;
	}
	const id = ++nextId;
	const timer: AnyTimer = { id, callback, interval: repeat ? duration : undefined, sequence: 0, timeout: 0 };
	MapSet(timersById, id, timer);
	insertTimer(timer, duration);
	return id;
}

function eraseTimer(timer: Timer) {
	ArraySplice(timersByTime, timerLowerBound(timer), 1);
	MapDelete(timersById, timer.id);
}

const requestSchedule = makeMicrotaskDebounce(() => schedule(nextTimeout));

function scheduleTimer(timer: Timer) {
	if (timer.timeout < nextTimeout) {
		nextTimeout = timer.timeout;
		requestSchedule();
	}
}

function runTimers(now?: unknown) {
	if (typeof now === "number") {
		const skip = now - steadyClockTime();
		if (skip > skippedTime) {
			skippedTime = skip;
		}
	}
	nextTimeout = Number_MAX_SAFE_INTEGER;
	const sequenceLimit = nextSequence;
	let time = 0;
	let timer = timersByTime[0];
	while (timer) {
		if (time < timer.timeout) {
			time = currentTime();
		}
		if (time < timer.timeout || timer.sequence >= sequenceLimit) {
			scheduleTimer(timer);
			break;
		}
		ArrayShift(timersByTime);
		if (timer.interval === undefined) {
			MapDelete(timersById, timer.id);
		} else {
			insertTimer(timer, timer.interval);
		}
		try {
			timer.callback();
		} catch (error) {
			reportException(error);
		}
		timer = timersByTime[0];
	}
}

function clearTimer(id: unknown) {
	const timer = MapGet(timersById, id);
	if (timer) {
		eraseTimer(timer);
	}
}

// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#dom-clearinterval
export function clearInterval(id?: number): void;
export function clearInterval(id: unknown): void {
	clearTimer(id);
}

// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#dom-cleartimeout
export function clearTimeout(id?: number): void;
export function clearTimeout(id: unknown): void {
	clearTimer(id);
}

// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#dom-setinterval
export function setInterval(handler: string, timeout?: number): number;
export function setInterval<Args extends unknown[]>(handler: (...args: Args) => unknown, timeout?: number, ...args: Args): number;
export function setInterval(callbackOrCodeString: unknown, delay: unknown, ...args: unknown[]): number {
	const handler = coerceHandler(callbackOrCodeString, ...args);
	const interval = coerceInterval(delay);
	return initializeTimer(handler, interval, true);
}

// https://html.spec.whatwg.org/multipage/timers-and-user-prompts.html#dom-settimeout
export function setTimeout(handler: string, timeout?: number): number;
export function setTimeout<Args extends unknown[]>(handler: (...args: Args) => unknown, timeout?: number, ...args: Args): number;
export function setTimeout(callbackOrCodeString: unknown, delay: unknown, ...args: unknown[]): number {
	const handler = coerceHandler(callbackOrCodeString, ...args);
	const interval = coerceInterval(delay);
	return initializeTimer(handler, interval, false);
}
