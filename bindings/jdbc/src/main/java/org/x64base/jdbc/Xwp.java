// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.sql.*;
import java.util.*;

/** x64base XWP v1.4, docs/contracts/X64BASE_XWP_V1.md. One decoder per session. */
final class Xwp {
    static final int MAX = 1 << 24;
    private int statement;
    private int[] columns;

    static SQLException invalid() {
        return new SQLNonTransientConnectionException("Invalid XWP message", "08P01");
    }

    static final class Message {
        final char type;
        final List<Object> fields = new ArrayList<>();
        Message(char type) { this.type = type; }

        byte[] encode() throws IOException, SQLException {
            ByteArrayOutputStream buffer = new ByteArrayOutputStream();
            DataOutputStream out = new DataOutputStream(buffer);
            if (type == 0) out.writeInt(0x58575000);
            else {
                out.writeByte(type);
                out.writeInt(0);
            }
            for (Object field : fields) {
                if (field instanceof Byte) out.writeByte((Byte) field);
                else if (field instanceof Short) out.writeShort((Short) field);
                else if (field instanceof Integer) out.writeInt((Integer) field);
                else if (field instanceof Long) out.writeLong((Long) field);
                else if (field instanceof State) out.writeBytes(((State) field).value);
                else if (field instanceof String) {
                    String text = (String) field;
                    if (text.indexOf(0) >= 0 || text.startsWith("\ufeff")
                            || !StandardCharsets.UTF_8.newEncoder().canEncode(text)) throw invalid();
                    bytes(out, text.getBytes(StandardCharsets.UTF_8));
                } else bytes(out, (byte[]) field);
                if (buffer.size() > MAX + 1) throw invalid();
            }
            byte[] result = buffer.toByteArray();
            if (type != 0) ByteBuffer.wrap(result).putInt(1, result.length - 1);
            return result;
        }

        private static void bytes(DataOutputStream out, byte[] data) throws IOException {
            out.writeInt(data.length);
            out.write(data);
        }
    }

    static final class State {
        final String value;
        State(String value) { this.value = value; }
    }

    static void send(OutputStream out, char type, Object... fields) throws IOException, SQLException {
        Message message = new Message(type);
        Collections.addAll(message.fields, fields);
        out.write(message.encode());
        out.flush();
    }

    Message read(DataInputStream in, boolean preamble) throws IOException, SQLException {
        if (preamble && in.readInt() != 0x58575000) throw invalid();
        char type = preamble ? 0 : (char) in.readUnsignedByte();
        if (!preamble && type == 0) throw invalid();
        int length = preamble ? 8 : in.readInt();
        if (length < 4 || length > MAX) throw invalid();
        byte[] payload = new byte[length - 4];
        in.readFully(payload);
        Message message = new Message(type);
        Reader r = new Reader(ByteBuffer.wrap(payload), message.fields);
        try {
            switch (type) {
                case 0: r.u16(); r.u16(); break;
                case 'H': r.u16(); r.u16(); r.text(); r.text(); r.text(); r.options(); break;
                case 'w': r.u16(); r.u16(); r.text(); r.text(); r.i32(); r.i64(); r.i32(); r.options(); break;
                case 'A': case 'a': r.text(); r.text(); break;
                case 'Q': r.i32(); r.text(); r.i32(); r.i32(); break;
                case 'F': r.i32(); r.i32(); break;
                case 'C': case 'P': case 'p': r.i32(); break;
                case 'M': r.i32(); r.u8(); r.text(); r.text(); break;
                case 'K': r.i32(); r.i64(); break;
                case 'X': break;
                case 'T': int op = r.u8(); if (op < 1 || op > 4) throw invalid(); break;
                case 'z': int status = r.u8(); if (status != 'I' && status != 'T') throw invalid(); break;
                case 'n': case 'e':
                    r.i32(); r.state();
                    if (type == 'e') r.i32();
                    r.text(); r.text(); break;
                case 'l': r.i32(); r.u16(); r.i64(); r.flag(); r.bytes(); break;
                case 'c': r.i32(); r.i64(); r.flag(); r.text(); break;
                case 'd':
                    statement = r.i32();
                    columns = new int[r.u16()];
                    for (int i = 0; i < columns.length; i++) {
                        r.text(); r.text(); r.u8(); r.i32(); r.u16(); r.flag();
                        columns[i] = r.i32();
                        r.text();
                    }
                    break;
                case 'r':
                    if (r.i32() != statement || columns == null || columns.length == 0) throw invalid();
                    int count = r.u16();
                    if ((long) count * columns.length > payload.length) throw invalid();
                    for (int row = 0; row < count; row++)
                        for (int column : columns) r.cell(column);
                    break;
                default: throw invalid();
            }
        } catch (java.nio.BufferUnderflowException | java.nio.charset.CharacterCodingException bad) {
            throw invalid();
        }
        if (r.data.hasRemaining()) throw invalid();
        return message;
    }

    // Keep wire widths (including unsigned bit patterns and raw IEEE doubles).
    private static final class Reader {
        final ByteBuffer data;
        final List<Object> fields;
        Reader(ByteBuffer data, List<Object> fields) { this.data = data; this.fields = fields; }
        int u8() { byte b = data.get(); fields.add(b); return b & 255; }
        int u16() { short s = data.getShort(); fields.add(s); return s & 65535; }
        int i32() { int i = data.getInt(); fields.add(i); return i; }
        void i64() { fields.add(data.getLong()); }
        void flag() throws SQLException { if (u8() > 1) throw invalid(); }

        byte[] raw(int size) throws SQLException {
            if (size < 0 || size > data.remaining()) throw invalid();
            byte[] value = new byte[size];
            data.get(value);
            return value;
        }

        void bytes() throws SQLException { fields.add(raw(data.getInt())); }

        String text() throws IOException, SQLException {
            ByteBuffer bytes = ByteBuffer.wrap(raw(data.getInt()));
            String value = StandardCharsets.UTF_8.newDecoder().decode(bytes).toString();
            if (value.indexOf(0) >= 0 || value.startsWith("\ufeff")) throw invalid();
            fields.add(value);
            return value;
        }

        void state() throws SQLException {
            String value = new String(raw(5), StandardCharsets.US_ASCII);
            if (!value.matches("[0-9A-Z]{5}")) throw invalid();
            fields.add(new State(value));
        }

        void options() throws IOException, SQLException {
            Set<String> keys = new HashSet<>();
            for (int n = u16(); n > 0; n--) {
                String key = text();
                if (!key.matches("[a-z0-9_]+") || !keys.add(key)) throw invalid();
                text();
            }
        }

        void cell(int type) throws IOException, SQLException {
            int tag = u8();
            if (tag == 0) return;
            if (tag == 2) return; // XWP 7.6 permits any oversized value.
            if (tag != 1) throw invalid();
            switch (type) {
                case Types.CHAR: case Types.VARCHAR: case Types.DECIMAL: case Types.LONGVARCHAR: text(); break;
                case Types.BIGINT: case Types.DOUBLE: case Types.TIMESTAMP_WITH_TIMEZONE: i64(); break;
                case Types.INTEGER: case Types.DATE: i32(); break;
                case Types.BOOLEAN: flag(); break;
                case Types.LONGVARBINARY: bytes(); break;
                default: throw invalid();
            }
        }
    }
}
