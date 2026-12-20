package com.zyperos.installer.core;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * A small JSON reader for the app's own data (installer-data.json) and GitHub's release answer:
 * objects as {@link Map}s in their order, arrays as {@link List}s, strings, numbers as
 * {@link Long} or {@link Double}, booleans, and null. Plain Java, so the unit tests run it on any
 * JVM, as the app does. A text that isn't JSON is an {@link IllegalArgumentException}.
 */
public final class Json {
    private final String s;
    private int i;

    private Json(String s) {
        this.s = s;
    }

    public static Object parse(String text) {
        Json j = new Json(text);
        j.space();
        Object v = j.value();
        j.space();
        if (j.i != j.s.length()) throw j.bad("text after the value");
        return v;
    }

    private IllegalArgumentException bad(String why) {
        return new IllegalArgumentException("Not JSON at " + i + ": " + why);
    }

    private void space() {
        while (i < s.length() && " \t\r\n".indexOf(s.charAt(i)) >= 0) i++;
    }

    private char peek() {
        if (i >= s.length()) throw bad("it ends early");
        return s.charAt(i);
    }

    private void expect(String word) {
        if (!s.startsWith(word, i)) throw bad("expected " + word);
        i += word.length();
    }

    private Object value() {
        char c = peek();
        switch (c) {
            case '{':
                return object();
            case '[':
                return array();
            case '"':
                return string();
            case 't':
                expect("true");
                return Boolean.TRUE;
            case 'f':
                expect("false");
                return Boolean.FALSE;
            case 'n':
                expect("null");
                return null;
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return number();
                throw bad("unexpected '" + c + "'");
        }
    }

    private Map<String, Object> object() {
        Map<String, Object> out = new LinkedHashMap<>();
        i++;
        space();
        if (peek() == '}') {
            i++;
            return out;
        }
        while (true) {
            space();
            if (peek() != '"') throw bad("a key");
            String key = string();
            space();
            expect(":");
            space();
            out.put(key, value());
            space();
            char c = peek();
            i++;
            if (c == '}') return out;
            if (c != ',') throw bad("expected , or }");
        }
    }

    private List<Object> array() {
        List<Object> out = new ArrayList<>();
        i++;
        space();
        if (peek() == ']') {
            i++;
            return out;
        }
        while (true) {
            space();
            out.add(value());
            space();
            char c = peek();
            i++;
            if (c == ']') return out;
            if (c != ',') throw bad("expected , or ]");
        }
    }

    private String string() {
        StringBuilder b = new StringBuilder();
        i++;
        while (true) {
            char c = peek();
            i++;
            if (c == '"') return b.toString();
            if (c < 0x20) throw bad("a control character in a string");
            if (c != '\\') {
                b.append(c);
                continue;
            }
            char e = peek();
            i++;
            switch (e) {
                case '"': b.append('"'); break;
                case '\\': b.append('\\'); break;
                case '/': b.append('/'); break;
                case 'b': b.append('\b'); break;
                case 'f': b.append('\f'); break;
                case 'n': b.append('\n'); break;
                case 'r': b.append('\r'); break;
                case 't': b.append('\t'); break;
                case 'u':
                    if (i + 4 > s.length()) throw bad("a short \\u escape");
                    try {
                        b.append((char) Integer.parseInt(s.substring(i, i + 4), 16));
                    } catch (NumberFormatException x) {
                        throw bad("a \\u escape that isn't hex");
                    }
                    i += 4;
                    break;
                default:
                    throw bad("an escape \\" + e);
            }
        }
    }

    private Object number() {
        int start = i;
        if (peek() == '-') i++;
        while (i < s.length() && "0123456789".indexOf(s.charAt(i)) >= 0) i++;
        boolean real = false;
        if (i < s.length() && s.charAt(i) == '.') {
            real = true;
            i++;
            while (i < s.length() && "0123456789".indexOf(s.charAt(i)) >= 0) i++;
        }
        if (i < s.length() && (s.charAt(i) == 'e' || s.charAt(i) == 'E')) {
            real = true;
            i++;
            if (i < s.length() && (s.charAt(i) == '+' || s.charAt(i) == '-')) i++;
            while (i < s.length() && "0123456789".indexOf(s.charAt(i)) >= 0) i++;
        }
        String t = s.substring(start, i);
        try {
            return real ? (Object) Double.parseDouble(t) : (Object) Long.parseLong(t);
        } catch (NumberFormatException x) {
            throw bad("a number " + t);
        }
    }

    // ---- reading what was parsed, with its kind checked -----------------------------------

    @SuppressWarnings("unchecked")
    public static Map<String, Object> obj(Object v, String what) {
        if (v instanceof Map) return (Map<String, Object>) v;
        throw new IllegalArgumentException(what + " is not an object");
    }

    @SuppressWarnings("unchecked")
    public static List<Object> list(Object v, String what) {
        if (v instanceof List) return (List<Object>) v;
        throw new IllegalArgumentException(what + " is not an array");
    }

    public static String str(Map<String, Object> o, String key) {
        Object v = o.get(key);
        if (v instanceof String) return (String) v;
        throw new IllegalArgumentException(key + " is not a string");
    }

    /** A string, or null where the value is null */
    public static String strOrNull(Map<String, Object> o, String key) {
        Object v = o.get(key);
        if (v == null && o.containsKey(key)) return null;
        return str(o, key);
    }

    public static long num(Map<String, Object> o, String key) {
        Object v = o.get(key);
        if (v instanceof Long) return (Long) v;
        throw new IllegalArgumentException(key + " is not a whole number");
    }

    public static boolean bool(Map<String, Object> o, String key) {
        Object v = o.get(key);
        if (v instanceof Boolean) return (Boolean) v;
        throw new IllegalArgumentException(key + " is not true or false");
    }

    public static List<String> strings(Map<String, Object> o, String key) {
        List<String> out = new ArrayList<>();
        for (Object v : list(o.get(key), key)) {
            if (!(v instanceof String)) throw new IllegalArgumentException(key + " has a value that is not a string");
            out.add((String) v);
        }
        return out;
    }
}
