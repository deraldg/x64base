// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.nio.file.*;
import java.sql.*;
import java.util.concurrent.TimeUnit;
import org.junit.jupiter.api.*;

abstract class ScratchHost {
    private static Process host;
    private static Path server;
    private static BufferedReader replies;
    private static String url;

    @BeforeAll static void startHost(TestInfo test) throws Exception {
        String root = System.getenv("X64BASE_JDBC_BUILD_ROOT");
        if (root == null) return;
        Path build = Path.of(root, "build/Release");
        Path scratch = Files.createTempDirectory(Path.of("target").toAbsolutePath(), "jdbc-");
        Path keyed = scratch.resolve("keyed");
        Path fixtures = scratch.resolve("fixtures");
        server = scratch.resolve("server");
        boolean writes = test.getTestClass().orElseThrow() == WriteTest.class;
        if (writes) run(scratch, Path.of(root, "build-odbc-inspect/Release/odbc_inspect_fixture.exe").toString(),
                keyed.toString(), "--keyed");
        run(scratch, Path.of("target/fixture.exe").toAbsolutePath().toString(), fixtures.toString());
        java.util.List<String> command = new java.util.ArrayList<>();
        command.add(build.resolve("sqld_test_host.exe").toString());
        if (writes) command.add("--write");
        command.add(build.resolve("x64base_sqld.exe").toString());
        command.add(server.toString());
        command.add("fixtures=" + fixtures);
        // The read-only host preserves Cascade's external indexes. Never expose it to the writer.
        command.add(writes ? "keyed=" + keyed : "cascade=" + Path.of(root, "dottalkpp/data/systems/cascade_erp/dbf"));
        host = new ProcessBuilder(command)
                .directory(scratch.toFile()).redirectError(ProcessBuilder.Redirect.INHERIT).start();
        replies = new BufferedReader(new InputStreamReader(host.getInputStream()));
        Path port = server.resolve("port");
        for (int i = 0; i < 600 && host.isAlive() && !Files.exists(port); i++) Thread.sleep(100);
        if (!host.isAlive() || !Files.exists(port)) throw new IOException("Scratch server failed to start");
        int number = Integer.parseInt(Files.readString(port).trim());
        if (number == 8766 || number < 1 || number > 65535) throw new IOException("Unsafe test port");
        String banner = replies.readLine();
        if (banner == null || !banner.startsWith("ready 127.0.0.1:" + number + " ") ||
                writes != banner.endsWith(" read_write")) throw new IOException("Unexpected scratch host");
        url = "jdbc:x64base://127.0.0.1:" + number + "/";
    }

    private static void run(Path cwd, String... command) throws Exception {
        Process p = new ProcessBuilder(command).directory(cwd.toFile()).redirectOutput(ProcessBuilder.Redirect.DISCARD)
                .redirectError(ProcessBuilder.Redirect.INHERIT).start();
        if (p.waitFor() != 0) throw new IOException("Fixture setup failed");
    }

    static Connection connect(String db, boolean reader) throws Exception {
        if (host == null || !host.isAlive()) throw new IOException("No isolated host");
        return DriverManager.getConnection(url + db, reader ? "member.ai.sqldreader" : "member.ai.sqldtest",
                Files.readString(server.resolve(reader ? "token.reader" : "token")).trim());
    }

    static void reset() throws IOException {
        host.getOutputStream().write("reset\n".getBytes(java.nio.charset.StandardCharsets.US_ASCII));
        host.getOutputStream().flush();
        String line = replies.readLine();
        if (!"reset ok".equals(line)) throw new IOException("Scratch reset failed: " + line);
    }

    @AfterAll static void stopHost() throws Exception {
        if (host != null) {
            host.getOutputStream().close();
            if (!host.waitFor(30, TimeUnit.SECONDS) || host.exitValue() != 0)
                throw new IOException("Scratch host did not exit cleanly");
            host = null;
        }
    }
}
