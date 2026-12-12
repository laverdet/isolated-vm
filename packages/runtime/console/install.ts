import "@isolated-vm/intrinsics/install";
import { console } from "@isolated-vm/runtime/console";
import { exposeNamespace } from "@isolated-vm/runtime/webidl";

exposeNamespace("console", console);
