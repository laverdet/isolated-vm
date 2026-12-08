declare module "isolated-vm:capability/timers" {
	import type { Reference } from "@isolated-vm/experimental/runtime";

	/**
	 * Hands the host a reference to the function which runs the timers that are due. Passing `now`
	 * skips the realm's timer clock ahead to it.
	 */
	export function initialize(wake: Reference<(now?: number) => void>): void;

	/** Asks the host to invoke the wake function at `timeout`, an absolute `steadyClockTime()` timestamp. */
	export function schedule(timeout: number): void;
}
