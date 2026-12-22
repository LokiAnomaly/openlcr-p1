/* Compact PC-link v1 frame codec: CRC-8/ATM and bounded streaming parser. */
#include "pc_codec.h"

uint8_t pc_crc8(const uint8_t *data, uint8_t len)
{
    uint8_t crc = 0U;
    for (uint8_t i = 0U; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            bool high = (crc & 0x80U) != 0U;
            crc = (uint8_t)(crc << 1);
            if (high) {
                crc ^= 0x07U;
            }
        }
    }
    return crc;
}

uint8_t pc_frame_encode(uint8_t *out, uint8_t seq, uint8_t cmd,
                        const uint8_t *payload, uint8_t payload_len)
{
    if (out == 0 || payload_len > PC_MAX_PAYLOAD) {
        return 0U;
    }
    out[0] = 0xA5U;
    out[1] = 0x5AU;
    out[2] = payload_len;
    out[3] = seq;
    out[4] = cmd;
    for (uint8_t i = 0U; i < payload_len; ++i) {
        out[5U + i] = payload[i];
    }
    uint8_t total = (uint8_t)(6U + payload_len);
    out[total - 1U] = pc_crc8(&out[2], (uint8_t)(3U + payload_len));
    return total;
}

void pc_parser_reset(pc_parser_t *parser)
{
    if (parser != 0) {
        parser->count = 0U;
    }
}

static void resync(pc_parser_t *parser, uint8_t byte)
{
    parser->count = 0U;
    if (byte == 0xA5U) {
        parser->buf[0] = byte;
        parser->count = 1U;
    }
}

uint8_t pc_parser_feed(pc_parser_t *parser, uint8_t byte,
                       uint8_t *seq, uint8_t *cmd,
                       const uint8_t **payload, uint8_t *payload_len)
{
    if (parser == 0) {
        return 0U;
    }
    if (parser->count == 0U) {
        if (byte == 0xA5U) {
            parser->buf[0] = byte;
            parser->count = 1U;
        }
        return 0U;
    }
    if (parser->count == 1U) {
        if (byte == 0x5AU) {
            parser->buf[1] = byte;
            parser->count = 2U;
        } else if (byte != 0xA5U) {
            parser->count = 0U;
        }
        return 0U;
    }
    if (parser->count == 2U) {
        if (byte > PC_MAX_PAYLOAD) {
            resync(parser, byte);
        } else {
            parser->buf[2] = byte;
            parser->count = 3U;
        }
        return 0U;
    }

    parser->buf[parser->count++] = byte;
    uint8_t payload_size = parser->buf[2];
    uint8_t total = (uint8_t)(6U + payload_size);
    if (parser->count < total) {
        return 0U;
    }

    uint8_t expected = parser->buf[total - 1U];
    if (pc_crc8(&parser->buf[2], (uint8_t)(3U + payload_size)) != expected) {
        resync(parser, byte);
        return 0U;
    }

    if (seq != 0) {
        *seq = parser->buf[3];
    }
    if (cmd != 0) {
        *cmd = parser->buf[4];
    }
    if (payload != 0) {
        *payload = &parser->buf[5];
    }
    if (payload_len != 0) {
        *payload_len = payload_size;
    }
    parser->count = 0U;
    return 1U;
}
