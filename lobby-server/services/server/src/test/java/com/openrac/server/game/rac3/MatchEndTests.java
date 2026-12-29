package com.openrac.server.game.rac3;

import org.junit.jupiter.api.Assertions;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;

import com.openrac.common.model.results.Score;
import com.openrac.server.game.match.Observation;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.List;

/**
 * Reads the final scores out of Up Your Arsenal's own packets.
 */

@DisplayName("Match End Tests")
class MatchEndTests {

    @Test
    @DisplayName("Both halves of a wide room's end give every column of the scoreboard")
    void testWideColumns() {
        ByteBuffer frame = ByteBuffer.allocate(106).order(ByteOrder.LITTLE_ENDIAN);
        ByteBuffer wide = ByteBuffer.allocate(145).order(ByteOrder.LITTLE_ENDIAN);

        frame.put(2, (byte) 5).putShort(16, (short) 3).putShort(18, (short) 4).putInt(30, -1).putShort(34, (short) 0x123);
        wide.put(0, (byte) 24).putShort(61, (short) 42).putShort(63, (short) 9).putShort(95, (short) 2);
        wide.put(112, (byte) 3).put(128, (byte) 4).put(144, (byte) 5);

        Observation end = MatchEnd.read(frame, wide);

        Assertions.assertEquals(5, end.reason());
        Assertions.assertEquals(-1, end.objective());
        Assertions.assertEquals(List.of(3, 4), end.teams());
        Assertions.assertEquals(24, end.scores().size());
        Assertions.assertEquals(0x123, end.scores().getFirst().kills());
        Assertions.assertEquals(new Score(42, 9, 2, 3, 4, 5), end.scores().getLast());
    }
}
