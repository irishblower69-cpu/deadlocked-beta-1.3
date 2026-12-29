package com.openrac.server.game.rac3;

import com.openrac.common.model.results.Score;
import com.openrac.server.game.match.Observation;
import com.openrac.server.system.constants.MessageConstants;
import com.openrac.server.system.constants.Rac3Constants;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;

/**
 * Reads the end of a match from Up Your Arsenal's own packets, whose lengths the relay has checked.
 */

final class MatchEnd {
    private MatchEnd() {}

    /**
     * @param packet The end of match packet, in the game's byte order.
     * @param wide The columns past the eighth, or null in a room of eight.
     * @return What the game told its players.
     */

    static Observation read(ByteBuffer packet, ByteBuffer wide) {
        List<Score> scores = new ArrayList<>();

        readColumns(scores, packet, Rac3Constants.MATCH_SCORES_OFFSET, Rac3Constants.RETAIL_CLIENTS);

        // Wide parties send the other columns ahead of it.
        if (wide != null) readColumns(scores, wide, 1, wide.get(0) - Rac3Constants.RETAIL_CLIENTS);

        return new Observation(Byte.toUnsignedInt(packet.get(MessageConstants.MATCH_REASON_OFFSET)),
                packet.getInt(Rac3Constants.MATCH_OBJECTIVE_OFFSET), Short.toUnsignedInt(packet.getShort(Rac3Constants.MATCH_BLUE_OFFSET)),
                Short.toUnsignedInt(packet.getShort(Rac3Constants.MATCH_RED_OFFSET)), scores);
    }

    /**
     * Reads score columns the way the game stores them: kills and deaths in pairs, then one array
     * per other value.
     * @param scores The scores so far.
     * @param data The packet.
     * @param base Where its first array starts.
     * @param count How many columns it has.
     */

    private static void readColumns(List<Score> scores, ByteBuffer data, int base, int count) {
        for (int i = 0; i < count; i++) {
            int kills = Short.toUnsignedInt(data.getShort(base + 4 * i));
            int deaths = Short.toUnsignedInt(data.getShort(base + 4 * i + 2));
            int suicides = Short.toUnsignedInt(data.getShort(base + 4 * count + 2 * i));
            int first = Byte.toUnsignedInt(data.get(base + 6 * count + i));
            int second = Byte.toUnsignedInt(data.get(base + 7 * count + i));
            int third = Byte.toUnsignedInt(data.get(base + 8 * count + i));

            scores.add(new Score(kills, deaths, suicides, first, second, third));
        }
    }
}
