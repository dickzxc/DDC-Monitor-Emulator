(function (root) {
    'use strict';

    const SOF1 = 0xAA;
    const SOF2 = 0x55;
    const MAX_PAYLOAD = 1280;
    const RESPONSE_FLAG = 0x80;

    function crc16(bytes) {
        let crc = 0xFFFF;
        for (let i = 0; i < bytes.length; i++) {
            crc ^= bytes[i] << 8;
            for (let bit = 0; bit < 8; bit++) {
                if (crc & 0x8000) {
                    crc = ((crc << 1) ^ 0x1021) & 0xFFFF;
                } else {
                    crc = (crc << 1) & 0xFFFF;
                }
            }
        }
        return crc & 0xFFFF;
    }

    function buildFrame(command, payload) {
        const data = payload || new Uint8Array(0);
        if (data.length > MAX_PAYLOAD) {
            throw new Error('Payload too large');
        }
        const frame = new Uint8Array(7 + data.length);
        frame[0] = SOF1;
        frame[1] = SOF2;
        frame[2] = command & 0xFF;
        frame[3] = data.length & 0xFF;
        frame[4] = (data.length >> 8) & 0xFF;
        frame.set(data, 5);
        const crc = crc16(frame.subarray(2, 5 + data.length));
        frame[5 + data.length] = crc & 0xFF;
        frame[6 + data.length] = (crc >> 8) & 0xFF;
        return frame;
    }

    function toHex(bytes, maxBytes) {
        const limit = typeof maxBytes === 'number' ? Math.min(bytes.length, maxBytes) : bytes.length;
        const parts = [];
        for (let i = 0; i < limit; i++) {
            parts.push(bytes[i].toString(16).padStart(2, '0').toUpperCase());
        }
        let text = parts.join(' ');
        if (limit < bytes.length) {
            text += ` … (${bytes.length} bytes)`;
        }
        return text;
    }

    const api = {
        SOF1,
        SOF2,
        MAX_PAYLOAD,
        RESPONSE_FLAG,
        crc16,
        buildFrame,
        toHex
    };

    root.DDCProtocol = api;
    if (typeof module !== 'undefined' && module.exports) {
        module.exports = api;
    }
})(typeof globalThis !== 'undefined' ? globalThis : this);
