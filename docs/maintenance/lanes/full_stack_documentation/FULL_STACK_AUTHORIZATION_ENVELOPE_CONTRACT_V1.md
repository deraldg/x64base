# Full-Stack Authorization Envelope Contract V1

Date: 2026-10-15. Lane: `AIF-171`.

Status: review candidate for the current recipe.

The validator checks structure only. An example, a passing validation or a
GRANTED field alone conveys no authority. Confirm the actual owner directive
and the reviewed plan before applying. The current recipe governs execution.

## 1. Problem

The lane has used approval paragraphs shaped like this:

```text
Authorize one exact apply. Apply and validate only. Do not generate manuals,
mutate the website, enter publication, stage, commit, push, deploy, or touch the
staging tree.
```

That was safe but poorly normalized. It mixes six independent questions:

1. what operation is authorized;
2. which exact targets are bound;
3. what work is intrinsic to completing the operation;
4. what evidence must be emitted;
5. where this operation stops;
6. what later operation needs its own authority.

The repeated `do not` tail is not a permission model. It is a manually copied
list that grows, drifts and wrongly suggests every neighboring action is always
forbidden. Some neighboring work is required completion work. Some is safe
report-only continuation. Some may be approved together in one integrated
operation graph. Only a materially different protected mutation needs a new
authorization boundary.

Historical approval records remain unchanged because they accurately record
what was asked and granted at the time.

## 2. Orthogonal envelope

Every new full-stack authorization envelope has these axes:

| Axis | Required answer |
| --- | --- |
| Identity | Lane, run, authorization id and operation name. |
| Mode | `MEASURE`, `PLAN`, `APPLY`, `ROLLBACK`, `DELIVER` or `PUBLISH`. |
| Binding | Exact plan, ledger, manifest or graph hashes. |
| Targets | A closed selector: named paths or rows in a bound ledger. |
| Completion | Intrinsic work that travels with the operation. |
| Evidence | Required result, readback and maintained-state records. |
| Stop state | The durable state produced when completion succeeds. |
| Continuation | What may run automatically, what becomes eligible, and what requires a new envelope. |

`not authorized` and `forbidden` are not synonyms:

- **intrinsic** -- necessary to complete the authorized operation; included;
- **automatic** -- safe deterministic response, such as rollback on failed
  readback; included;
- **eligible next** -- the operation makes a later step ready, but does not
  execute it;
- **new envelope** -- a materially different protected mutation or external
  side effect;
- **forbidden invariant** -- never valid in this repository role, regardless
  of the envelope, such as authoring original work in `C:/x64base` or pushing
  `development` to `main`.

Do not fill an approval with every conceivable `new envelope` operation. Name
the immediate next protected boundary. Repository-wide invariants are inherited
from the Portal seed and repository-role contract and are not recopied into
every approval.

## 3. What completion includes

An `APPLY` authorization includes the mechanics needed to make its result true:

- recheck the bound inputs and pre-state;
- create and verify the declared complete backup;
- perform the atomic or fail-closed write;
- read back the changed targets semantically and by hash where applicable;
- roll back automatically on failed apply or readback;
- emit the apply result, transcript and rollback record;
- refresh maintained run state and generated internal status projections that
  describe this operation, when those outputs are named in the plan.

These are not new business mutations. Requiring a second human approval for
each makes the gate ceremonial and increases opportunities for state drift.

Completion does not silently absorb a different producer or consumer. For
example, canonical harvest promotion may emit its result and refresh its run
pointer, but manual acceptance and website content mutation are different
protected targets.

## 4. Integrated operation graphs

Orthogonal gates do not require a fragmented workflow. A plan may define a
hash-bound directed operation graph and the owner may authorize the whole graph
once.

Each graph node still declares its own mode, targets, completion, evidence and
stop state. Each edge declares one of:

- `ON_PASS_AUTOMATIC` -- proceed without another prompt;
- `ON_PASS_REVIEW` -- stop for human review, not a new scope decision;
- `ON_PASS_NEW_ENVELOPE` -- a materially new protected mutation;
- `ON_FAIL_ROLLBACK` -- execute the bound rollback automatically;
- `ON_FAIL_STOP` -- preserve evidence and stop.

One graph authorization is valid only when every mutating node and target was
present in the reviewed graph hash. Adding a target changes the hash and needs
new authority. This permits a real beginning-to-end docflush without turning
`approve all` into an unbounded grant.

## 5. Machine-readable minimum

The canonical JSON shape is validated by
`tools/fullstack_docs/validate_authorization_envelope.py`.

```json
{
  "schema": "dottalk.fullstack.authorization_envelope.v1",
  "authorization_id": "AUTH-DOCFLUSH-20261013-001-M4-001",
  "lane": "AIF-171",
  "run_id": "DOCFLUSH-20261013-001-PHASE8-M4-001",
  "mode": "APPLY",
  "operation": "canonical_help_meta_harvest_promotion",
  "binding": {
    "plan_sha256": "09273118F2B72998F527855DC10E2342EE13124A7A27B90D3499A50F8078A744",
    "ledger_sha256": "A4FE5A542DD9F7AB45670FD27F5C8DB9C5A4C435B3A9BE653D2E861A7003B723"
  },
  "targets": {
    "selector": "BOUND_LEDGER_ROWS",
    "count": 7
  },
  "completion": [
    "PRESTATE_RECHECK",
    "COMPLETE_BACKUP",
    "FAIL_CLOSED_APPLY",
    "SEMANTIC_READBACK",
    "FRESHNESS_CHECK",
    "APPLY_RESULT",
    "MAINTAINED_STATE_REFRESH"
  ],
  "stop_state": "M4_APPLIED_E5_GREEN",
  "continuation": {
    "automatic": ["ROLLBACK_ON_FAILURE"],
    "eligible_next": ["M5_REMEASURE", "MANUAL_CANDIDATE_GENERATION"],
    "new_envelope": ["MANUAL_ACCEPTANCE", "WEBSITE_MUTATION"]
  },
  "owner_authorization": {
    "status": "GRANTED",
    "source": "DIRECT_USER_MESSAGE"
  }
}
```

This is the normalized representation of the quoted M4 approval, not a new
request to rerun that already completed apply.

## 6. Human approval form

The human-facing form is intentionally short:

```text
Authorize APPLY canonical HELP/META harvest promotion for
DOCFLUSH-20261013-001-PHASE8-M4-001, bound to plan 092731...8A744 and ledger
A4FE5A...3B723, selecting 7 ledger rows. Completion includes backup,
fail-closed apply, readback, E5 freshness, result evidence and maintained-state
refresh. Stop at M4_APPLIED_E5_GREEN. Manual acceptance and website mutation
remain the next protected consumer boundaries.
```

If the fields conflict with the owner directive, stop and reconcile them before applying.

## 7. Decision rule for a new gate

Require a new authorization envelope when at least one is true:

1. the target authority or repository changes;
2. the operation mode escalates, especially to `APPLY`, `DELIVER` or `PUBLISH`;
3. a new protected target is added;
4. an external system or remote state will change;
5. the reviewed plan, ledger, manifest or graph hash changes;
6. the owner explicitly reserved the transition.

Do not require a new envelope merely because the implementation moved from
backup to apply, apply to readback, readback to evidence emission, or evidence
emission to a named maintained-state refresh already bound in the plan.

## 8. Adoption

- New approval requests use the envelope and short human form.
- Historical approval text is not rewritten.
- Existing guarded tools keep their exact hash and authorization checks.
- The canonical HELP/META harvest apply tool accepts the envelope natively and
  binds its operation, run, plan hash, ledger hash, row selector/count,
  required completion controls and automatic rollback before any write. Its
  legacy prose authorization input remains only for historical replay.
- Orchestrators may combine nodes only through a reviewed operation graph.
- The active recipe treats evidence and maintained-state refresh as completion,
  not as accidental scope expansion.
