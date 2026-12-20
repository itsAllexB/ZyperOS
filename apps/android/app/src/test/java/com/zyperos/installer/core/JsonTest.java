package com.zyperos.installer.core;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertThrows;

import java.util.List;
import java.util.Map;
import org.junit.Test;

public class JsonTest {
    @Test
    public void readsWhatGitHubAndTheDataSay() {
        Map<String, Object> o = Json.obj(Json.parse(
                "{\"tag_name\": \"v1.1.1\", \"n\": -12, \"x\": 1.5e2, \"ok\": true, \"none\": null,"
                        + " \"a\": [1, \"two\", {\"b\": false}], \"s\": \"R36S-V12 \\u00b7 panel 4 \\\"q\\\"\\n\"}"), "o");
        assertEquals("v1.1.1", o.get("tag_name"));
        assertEquals(-12L, o.get("n"));
        assertEquals(150.0, o.get("x"));
        assertEquals(Boolean.TRUE, o.get("ok"));
        assertNull(Json.strOrNull(o, "none"));
        List<Object> a = Json.list(o.get("a"), "a");
        assertEquals(3, a.size());
        assertEquals(Boolean.FALSE, Json.obj(a.get(2), "b").get("b"));
        assertEquals("R36S-V12 · panel 4 \"q\"\n", o.get("s"));
    }

    @Test
    public void refusesWhatIsNotJson() {
        for (String bad : new String[]{"", "{", "{\"a\" 1}", "[1,]", "{\"a\": tru}", "\"\\x\"", "1 2", "{\"a\": 1,}"}) {
            assertThrows(bad, IllegalArgumentException.class, () -> Json.parse(bad));
        }
    }
}
