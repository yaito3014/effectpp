# effectpp

An effect system for C++ built on coroutines: a computation is a coroutine
returning `eff<T, Effs...>`, and it performs an operation of an effect in its
row with `co_yield`.

## Design decisions

These are settled. Reopen one only with a new argument or evidence.

- Handlers are algebraic: a handler clause can receive a one-shot, move-only
  `resumption<R, C>`, and dropping it aborts the computation. Why: abort,
  deferred resume, and generators then come from one mechanism, which is what
  justifies coroutines over passing a handler reference to a plain function. The
  alternative considered and rejected (2026-12-27) was the model of
  [Emela](https://github.com/emela-lang/emela), where a handler only returns a
  value and errors travel in a separate channel.
- Handlers are one-shot. A suspended coroutine frame cannot be copied, so a
  resumption runs at most once.
- A resumption clause is `C operator()(Op, resumption<R, C>)`, where `C` is the
  computation type `handle` returns, and `resume` returns a `C`: the clause
  returns it, awaits it and works on its result, or stores the resumption for
  later. Why: a clause that only chose between resuming and aborting
  (considered and rejected 2026-12-28) cannot keep a resumption past its own
  return, which rules out deferred resume and generators.
- A handler may define `on_return`, which maps the result of the handled
  computation to the result of `handle`. Why: a handler such as `maybe`, whose
  result type differs from the body's, should not need its caller to wrap the
  body first.
- Operations reach their handler by evidence passing: each promise holds one
  typed pointer per effect in its row. Why: the cost of an operation stays
  independent of the call depth between the perform site and the handler.
- The signature of a handler clause selects its path statically: returning the
  result type is a direct call with no suspension, returning an
  `eff<R, Req...>` is awaited in place, and taking a `resumption<R, C>`
  transfers to the frame that drives the handler.
- Handlers are installed one effect at a time: `handle<E>` removes `E` from the
  row and adds the effects the handler itself performs. Those are the rows of
  the clauses that return an `eff`, plus the `effect_list` a handler names as
  its member type `requirements`. A resumption clause returns the result type
  of `handle`, so its effects cannot be read from its signature and have to
  be declared.
- The surface follows Emela where it does not conflict with the above: an
  effect is an interface listing its operations, a handler is a class that
  implements all of them, and its constructor and destructor bracket the
  handled computation.

## Order of work

1. `eff<T>` with an empty row, `run`, `co_await` of sub-computations, exception
   propagation.
2. Evidence plumbing, `handle` with direct-call clauses, `state<S>`.
3. `resumption<R, C>` clauses, abort, `on_return`.
4. Awaitable clauses and handler requirements.
