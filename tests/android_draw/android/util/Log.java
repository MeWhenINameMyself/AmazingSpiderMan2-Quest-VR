// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.util;

public final class Log {
    public static final StringBuilder said = new StringBuilder();
    public static int i(String tag, String text) { said.append(text).append('\n'); return 0; }
    public static int w(String tag, String text) { said.append(text).append('\n'); return 0; }
    public static int e(String tag, String text) { said.append("E ").append(text).append('\n'); return 0; }
    public static int e(String tag, String text, Throwable t) {
        said.append("E ").append(text).append('\n');
        t.printStackTrace();
        return 0;
    }
}
