# EL-B C++ / DotTalk++ Runtime Integration Points

- **HELP runtime readback**: Add/standardize non-mutating runtime command/API to read HELP rows by key/recno for maintenance proof.
- **Transcript service**: Continue moving transcript capture into stable C++ service rather than shell piping.
- **DotScript execution contract**: Document and test DOTSCRIPT OUT behavior, script resolution, nesting, and transcript marker boundaries.
- **Workspace path command contract**: Keep SETPATH DBF/INDEXES and WORKSPACE OPEN DBF behavior stable for validation scripts.
- **SelfDoc source comments**: Patch C++ with usage/contract comments whenever command syntax or runtime proof surfaces change.
