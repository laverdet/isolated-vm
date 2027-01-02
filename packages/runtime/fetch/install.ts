import "@isolated-vm/intrinsics/install";
import { Headers, Request, Response } from "@isolated-vm/runtime/fetch";
import { exposeInterface } from "@isolated-vm/runtime/webidl";

exposeInterface(Headers);
exposeInterface(Request);
exposeInterface(Response);
