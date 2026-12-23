// A usage contract for a command that does not exist, read by the
// DESCRIBE_COMMAND regression spec. Never compiled; see README.md.
//
// @dottalk.usage v1
// owner: DOT|DSCSAMPLE
// command: DSCSAMPLE
// category: test
// status: supported
// noargs: usage
// effect: report
// mutates: none
// summary:
//   A sample contract with every mark the reader knows, and lines it refuses.
//
// usage:
//   DSCSAMPLE [ON | OFF]
//   DSCSAMPLE COPY <file>... [TO <folder> [NEW]]
//   DSCSAMPLE SIZE <cols>x<rows>
//   DSCSAMPLE RUN SELECT ...
//   DSCSAMPLE with no arguments prints this text
//   OTHER <name>
//
// aliases:
//   DSCS
//
