# EN-B v1.1 Source Tooling Repair

Status: `MESSAGE_CATALOG_PHASE22AE_6_5_10EN_B_SOURCE_TOOLING_REPAIR_V1_1_GREEN_SELFTEST_PASSED_ACTIVE_DATA_HELD`

## Repair Cause

EN-B v1 wrote the planned source/tooling files but failed its self-test. EN-B v1.1 repairs the Python import path and malformed generated Python source, then reruns syntax compilation and direct CLI self-test.

## Results

- EN-B v1 blocked status found: 1
- source/tooling files repaired: 10
- backup files created: 10
- Python py_compile passed: 1
- Python selftest passed: 1

## Boundary

- active HELP DBF write by EN-B v1.1: 0
- HELP DATA apply by EN-B v1.1: 0
- CMDHELPCHK apply by EN-B v1.1: 0
- latest pointer changed by EN-B v1.1: 0
- active CDX/LMDB rebuild by EN-B v1.1: 0
- C++ behavior changed by EN-B v1.1: 0

## Files

| Path | Existed before | Before SHA256 | After SHA256 |
|---|---:|---|---|
| docs/messaging/GENERATED_HELP_MAINTENANCE.md | 1 | d3a5b2c887d0a3a8b482e5c7e3fc30d454d3e14d978e5bb4370236340f3f391c | 84367161d82de80322c7bc69f686d3e629469b364af45dab5673fc2ebdea9756 |
| docs/messaging/contracts/generated_help_schema_contract.json | 1 | 3e68b453fbe649f6d9746e7515c5fccec07823cdfd09ffb55ffc632a85a14766 | a9723a64e2b4279da22519b1917370c9363aaddd753a681d07445a5d3857e0ff |
| docs/messaging/contracts/generated_help_runtime_smoke_contract.md | 1 | 0a041976fb3d31c9452429d22c8cb20a1eb453f26f2beab8cb64270cd2c308bf | 52e847960bd7464a2a9075372dcb5fc74ef331d9936f360574111bfa4ce5d131 |
| tools/messaging/help_generator/__init__.py | 1 | adc7696a5402d7a066d5c78fae443249c3c4391043d1828d34d80789dbee0ce2 | 20f6933effe33b1283ae84bfbbe03b8379c32615ae1308a51998b97e17e2f738 |
| tools/messaging/help_generator/status.py | 1 | 59ef50c4fb3c1c3536af0179d395f30a01664ac994245e78765c66feaa52a14c | 59ef50c4fb3c1c3536af0179d395f30a01664ac994245e78765c66feaa52a14c |
| tools/messaging/help_generator/schema.py | 1 | cc0a198d3b3aa27e8da1526ebbd9e03b4928810c6f36323a74def887c1a51785 | cc0a198d3b3aa27e8da1526ebbd9e03b4928810c6f36323a74def887c1a51785 |
| tools/messaging/help_generator/candidate_rows.py | 1 | 0afa7362e32799197935417ef5b74e47d9ebf8c771e2301f4de343e54a69025c | bff021d54e6fc5b9246e241bd27db8dc0d2a45665f5c383609f7295f11b8b880 |
| tools/messaging/help_generator/runtime_smoke.py | 1 | a7fb987e59d3ba03deb69eb1474b89dece7dbeffd647e875cefe885460a0b9d2 | b503f8af0a934c94ca04f3ba62204ba26757d8ec4a0274bdd4a5abc3da266348 |
| tools/messaging/help_generator/transcript_review.py | 1 | 8670c08b9b165c15e68f7d2fae494066bfa26aef24426d930053b5495ecfe611 | c5a1d5de200882db641590d939e39b74d41f91025c8dd8f0867f4053556c38ef |
| tools/messaging/help_generator/cli.py | 1 | f1157c5a3abc76c7ba6f414c9dd98377942ce550f7bfd3ebb0e99dc95c881472 | 61373163900794403d1bcee94473c62a702f514801fb9ba94d8de2b4fd307f0d |

## Failures

None.

## Next Gate

`HOLD_OR_RUN_PHASE22AE_6_5_10EO_B_CROSS_PLATFORM_HELP_GENERATOR_SOURCE_PATCH_VALIDATION`
