// SPDX-License-Identifier: GPL-3.0-or-later
// The PC's stand-in for this Android class, as far as InGameOptions.java uses it, on java.awt (tests/MenuPagesTest.java).
package android.content;

public class SharedPreferences {
    private final java.util.Map<String, Object> v = new java.util.HashMap<>();
    public boolean getBoolean(String k, boolean d) { return v.containsKey(k) ? (Boolean) v.get(k) : d; }
    public int getInt(String k, int d) { return v.containsKey(k) ? (Integer) v.get(k) : d; }
    public boolean contains(String k) { return v.containsKey(k); }
    public Editor edit() { return new Editor(); }

    public class Editor {
        public Editor putBoolean(String k, boolean x) { v.put(k, x); return this; }
        public Editor putInt(String k, int x) { v.put(k, x); return this; }
        public boolean commit() { return true; }
    }
}
