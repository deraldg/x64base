// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.nio.file.*;
import java.sql.SQLException;
import java.util.*;
import org.junit.jupiter.api.*;
import static org.junit.jupiter.api.Assertions.*;

class XwpTest {
    static DataInputStream input(byte[] bytes) {
        return new DataInputStream(new ByteArrayInputStream(bytes));
    }

    @TestFactory
    List<DynamicTest> goldenMessages() throws Exception {
        Path source = Path.of("../../docs/contracts/X64BASE_XWP_V1_VECTORS.txt");
        String[] samples = Files.readString(source).split("(?m)^-- ");
        assertEquals(57, samples.length - 1);
        List<DynamicTest> tests = new ArrayList<>();
        Xwp codec = new Xwp();
        for (int i = 1; i < samples.length; i++) {
            String[] lines = samples[i].split("\\R");
            ByteArrayOutputStream bytes = new ByteArrayOutputStream();
            for (String line : lines) {
                if (line.matches("    [0-9A-Fa-f]{2}( [0-9A-Fa-f]{2})* *"))
                    for (String hex : line.trim().split(" ")) bytes.write(Integer.parseInt(hex, 16));
            }
            byte[] wire = bytes.toByteArray();
            assertTrue(lines[0].endsWith("  " + wire.length + " bytes"), lines[0]);
            DataInputStream in = input(wire);
            // Decode in conversation order so ROWS uses the previous ROW_DESC.
            Xwp.Message message = codec.read(in, lines[0].contains("preamble"));
            assertEquals(0, in.available());
            tests.add(DynamicTest.dynamicTest(i + " " + lines[0],
                    () -> assertArrayEquals(wire, message.encode())));
        }
        return tests;
    }

    @Test
    void malformedFrames() {
        for (byte[] wire : List.of(new byte[]{'P',0,0,0,3}, new byte[]{'P',1,0,0,1},
                new byte[]{'X',0,0,0,5,1}, new byte[]{'P',0,0,0,5,1}, new byte[]{'B',0,0,0,4},
                new byte[]{'A',0,0,0,13,0,0,0,1,(byte) 0xff,0,0,0,0},
                new byte[]{'a',0,0,0,13,0,0,0,1,0,0,0,0,0})) {
            assertEquals("08P01", assertThrows(SQLException.class,
                    () -> new Xwp().read(input(wire), false)).getSQLState());
        }
    }
}
