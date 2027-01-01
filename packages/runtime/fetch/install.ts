import "@isolated-vm/intrinsics/install";
import { Headers } from "@isolated-vm/runtime/fetch";
import { exposeInterface } from "@isolated-vm/runtime/webidl";

exposeInterface(Headers);
