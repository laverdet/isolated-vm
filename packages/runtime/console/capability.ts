// Host implementation of `isolated-vm:capability/console`, for `@isolated-vm/runtime/console`
import { Capability } from "@isolated-vm/experimental";

/** Writes `log` messages to `process.stdout`, and `warn` and `error` messages to `process.stderr` */
export function makeDefaultConsoleCapability(): Capability {
	return new Capability({
		write: Capability.void((level: unknown, text: unknown) => {
			const stream = level === 0 ? process.stdout : process.stderr;
			// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
			stream.write(`${text}\n`);
		}),
	});
}
