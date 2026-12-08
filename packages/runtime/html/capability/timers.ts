// Host implementations of `isolated-vm:capability/timers`, for `@isolated-vm/runtime/html/timers`
import type { Reference } from "@isolated-vm/experimental";
import { Agent, Capability } from "@isolated-vm/experimental";

/** A timers capability. Disposing it cancels the pending wake, which keeps the host alive. */
export interface TimerCapability extends Disposable {
	readonly capability: Capability;
}

type Wake = Reference<(now?: number) => void>;

// Node clamps longer delays to 1ms
const maximumDelay = 2 ** 31 - 1;

/** Runs timers in real time, against `Agent.steadyClockTime()`. */
export function makeDefaultTimerCapability(): TimerCapability {
	let wake: Wake | undefined;
	let handle: NodeJS.Timeout | undefined;
	let deadline = Infinity;
	const capability = new Capability({
		initialize: Capability.void((reference: unknown) => {
			wake = reference as Wake;
		}),
		schedule: Capability.void((timeout: unknown) => {
			const next = Number(timeout);
			if (next < deadline) {
				clearTimeout(handle);
				deadline = next;
				const delay = Math.min(maximumDelay, Math.max(0, next - Agent.steadyClockTime()));
				handle = setTimeout(() => {
					handle = undefined;
					deadline = Infinity;
					void wake?.invoke([]);
				}, delay);
			}
		}),
	});
	return {
		capability,
		[Symbol.dispose]() {
			clearTimeout(handle);
		},
	};
}
