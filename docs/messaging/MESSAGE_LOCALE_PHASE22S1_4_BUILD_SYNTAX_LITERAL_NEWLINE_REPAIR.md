# Message Locale Phase 22S1.4 -- Build Syntax Literal-Newline Repair

Phase 22S1.4 repairs build-syntax fallout from literal escaped newline artifacts.

The build log showed:

```text
cmd_help.cpp warning C4067: unexpected tokens following preprocessor directive
message_catalog.hpp error C2017: illegal escape sequence
```

These are consistent with source text such as:

```text
#include "cli/output_router.hpp"\n#include "cli/settings.hpp"
```

or declarations inserted with literal `\n` at file scope.

This package performs only targeted escaped-newline repairs in files touched by
Phase 22S1:

```text
src/cli/cmd_help.cpp
src/help/message_catalog.hpp
src/help/message_catalog.cpp
src/cli/cmd_set.cpp
```

It does not globally replace `\n`, because C++ output strings intentionally use
that escape sequence.
