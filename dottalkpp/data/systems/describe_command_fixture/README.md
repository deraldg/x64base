# describe_command_fixture -- DQ-0069 regression input

`describe_command_sample.cpp` holds the usage contract of a command that does
not exist. The DESCRIBE_COMMAND regression spec builds a private HELP store
under `data/tmp/describe_command_help` from this file and from the real
`src/cli/cmd_tuptalk.cpp`, then asks DESCRIBE COMMAND about both. The file is
never compiled and never part of the published HELP store, which is built from
`src`.
