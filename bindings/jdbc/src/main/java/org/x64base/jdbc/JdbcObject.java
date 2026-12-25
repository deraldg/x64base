// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.lang.reflect.*;
import java.sql.*;

/** Dispatch only implemented JDBC signatures. Everything else fails explicitly. */
abstract class JdbcObject implements InvocationHandler {
    Object proxy;

    final <T> T as(Class<T> type) {
        if (proxy == null) proxy = Proxy.newProxyInstance(getClass().getClassLoader(), new Class<?>[]{type}, this);
        return type.cast(proxy);
    }

    static SQLException unsupported() {
        return new SQLFeatureNotSupportedException("Unsupported read-only JDBC operation", "0A000");
    }

    static int nonnegative(int n) throws SQLException {
        if (n < 0) throw new SQLException("Negative statement option", "HY092");
        return n;
    }

    @Override public final Object invoke(Object self, Method method, Object[] args) throws SQLException {
        String name = method.getName();
        switch (name) {
            case "equals": return self == args[0];
            case "hashCode": return System.identityHashCode(self);
            case "toString": return "x64base " + getClass().getSimpleName();
            case "isWrapperFor": return ((Class<?>) args[0]).isInstance(self);
            case "unwrap":
                if (((Class<?>) args[0]).isInstance(self)) return self;
                throw new SQLException("Invalid wrapper type", "HY000");
            default: return call(name, args == null ? new Object[0] : args);
        }
    }

    abstract Object call(String method, Object[] args) throws SQLException;
}
