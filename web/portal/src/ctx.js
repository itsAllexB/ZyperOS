// What a request knows about itself, found once in index.js and read by the
// layout: who is signed in, and how many requests wait in New (maintainers).
import { AsyncLocalStorage } from "node:async_hooks";

const store = new AsyncLocalStorage();
export const withContext = (ctx, fn) => store.run(ctx, fn);
export const context = () => store.getStore() || {};
