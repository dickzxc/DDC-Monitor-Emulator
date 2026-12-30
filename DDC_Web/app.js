'use strict';

const P = window.DDCProtocol;

const DEFAULT_EDID_HEX =
    '00FFFFFFFFFFFF000DC4C93B000000002424010380361F782A1395AE5145A0241050543FCF0081809500B30001010101010101010101023A801871382D40582C4500202F2100001E000000FD0830F01E2D3C000A202020202020000000FC004D41472032353546205832340A000000FF004243394D3038363930303134370159020348F14990010203041211133F230907058301000067030C00200038446DD85DC401788000000000000000E305C301E6060501555543E200CF6D1A0000020130F0E600000000008A4D80A070382C4030203500202F2100001AD29680A070382D4030203500202F2100001A19E680A07038644030203500202F2100001E002D';

const DEFAULT_CAPS =
    '(prot(monitor)type(LCD)model(CND)cmds(01 02 03 07 0C E3 F3)vcp(04 10 12 14(04 05 08 0B) 16 18 1A 60(0F 11 12) CC(01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0F 12 13 14 16 18 19 1A 1D 1E 21 23 24 25 30 31 32) D6(05))mswhql(1)asset_eep(40)mccs_ver(2.2))';

const CONFIG_MAGIC = 0x31434444;
const CONFIG_SIZE = 1084;
const EDID_SIZE = 256;
const CAPS_SIZE = 512;
const VCP_MAX = 48;
const CAPS_OFFSET = 28;
const EDID_OFFSET = 540;
const VCP_OFFSET = 796;

const CMD = {
    GET_INFO: 0x01,
    GET_CONFIG: 0x02,
    SET_CONFIG: 0x03,
    SAVE_CONFIG: 0x04,
    GET_EDID: 0x05,
    SET_EDID: 0x06,
    LOAD_CONFIG: 0x07,
    HPD_PULSE: 0x08,
    GET_DEFAULT_CONFIG: 0x09,
    TEST_DOWNSTREAM: 0x0A
};

const STATUS_TEXT = {
    0: '成功',
    1: '未知命令',
    2: '数据长度错误',
    3: '配置内容无效',
    4: 'Flash 擦除失败',
    5: 'Flash 编程失败',
    6: 'Flash 校验失败',
    7: 'Flash 中没有有效配置',
    8: '设备忙'
};

const SCDC_ERROR_TEXT = {
    1: '0x54 地址无应答',
    2: 'SCDC 数据无应答',
    3: '传输超时',
    4: '启动超时（总线不空闲或位时序未推进）',
    5: '队列已满或参数无效'
};

const VCP_NAMES = {
    0x02: 'New Control Value',
    0x04: '恢复出厂默认',
    0x05: '恢复亮度和对比度',
    0x08: '恢复出厂默认颜色',
    0x10: '亮度',
    0x12: '对比度',
    0x14: '色彩预设',
    0x16: '红色增益',
    0x18: '绿色增益',
    0x1A: '蓝色增益',
    0x52: '厂商自定义',
    0x60: '输入源',
    0x62: '音量',
    0x6C: '红色黑位',
    0x6E: '绿色黑位',
    0x70: '蓝色黑位',
    0xCC: '厂商自定义',
    0xD6: '电源模式',
    0xDF: '厂商自定义',
    0xE6: '厂商自定义'
};

const $ = (id) => document.getElementById(id);

const el = {
    connectionDot: $('connectionDot'),
    connectionLabel: $('connectionLabel'),
    connectionDetail: $('connectionDetail'),
    btnConnect: $('btnConnect'),
    btnDisconnect: $('btnDisconnect'),
    sourceBadge: $('sourceBadge'),
    deviceSummary: $('deviceSummary'),
    btnGetInfo: $('btnGetInfo'),
    btnTestDownstream: $('btnTestDownstream'),
    infoProtocol: $('infoProtocol'),
    infoFirmware: $('infoFirmware'),
    infoConfigSize: $('infoConfigSize'),
    infoSlot: $('infoSlot'),
    infoSeq: $('infoSeq'),
    infoSource: $('infoSource'),
    infoScDC: $('infoScDC'),
    infoScDCLast: $('infoScDCLast'),
    infoScDCLevels: $('infoScDCLevels'),
    infoState: $('infoState'),
    infoLink: $('infoLink'),
    btnReadConfigTop: $('btnReadConfigTop'),
    btnDefaults: $('btnDefaults'),
    btnLoadFlash: $('btnLoadFlash'),
    btnHpdPulse: $('btnHpdPulse'),
    edidHex: $('edidHex'),
    edidValidation: $('edidValidation'),
    edidHeaderStatus: $('edidHeaderStatus'),
    checksum0Status: $('checksum0Status'),
    checksum1Status: $('checksum1Status'),
    edidExtCount: $('edidExtCount'),
    edidSummary: $('edidSummary'),
    fMfg: $('fMfg'),
    fProduct: $('fProduct'),
    fSerial: $('fSerial'),
    fWeek: $('fWeek'),
    fYear: $('fYear'),
    fName: $('fName'),
    fSerialText: $('fSerialText'),
    btnReadEdid: $('btnReadEdid'),
    btnImportEdid: $('btnImportEdid'),
    fileEdid: $('fileEdid'),
    btnExportEdid: $('btnExportEdid'),
    btnFixChecksum: $('btnFixChecksum'),
    btnEdidNormalize: $('btnEdidNormalize'),
    fBrightness: $('fBrightness'),
    fBrightnessMax: $('fBrightnessMax'),
    fContrast: $('fContrast'),
    fContrastMax: $('fContrastMax'),
    fCaps: $('fCaps'),
    capsCount: $('capsCount'),
    capsWarning: $('capsWarning'),
    btnCapsDefault: $('btnCapsDefault'),
    vcpTableBody: $('vcpTableBody'),
    btnParseVcp: $('btnParseVcp'),
    btnAddVcp: $('btnAddVcp'),
    fBksv: $('fBksv'),
    fBcaps: $('fBcaps'),
    fHdcp2: $('fHdcp2'),
    fScdcSink: $('fScdcSink'),
    fScdcTmds: $('fScdcTmds'),
    fScdcCfg0: $('fScdcCfg0'),
    bksvBalance: $('bksvBalance'),
    logOutput: $('logOutput'),
    btnClearLog: $('btnClearLog'),
    footerHint: $('footerHint'),
    btnReadConfig: $('btnReadConfig'),
    btnApplyRam: $('btnApplyRam'),
    btnSaveFlash: $('btnSaveFlash'),
    toast: $('toast')
};

const state = {
    edid: new Uint8Array(EDID_SIZE),
    caps: DEFAULT_CAPS,
    edidTextValid: true,
    vcpEntries: []
};

let toastTimer = null;
let edidDebounce = null;

function clamp(value, minimum, maximum) {
    return Math.max(minimum, Math.min(maximum, value));
}

function ascii(value) {
    return String.fromCharCode.apply(null, value);
}

function escapeHtml(value) {
    return String(value)
        .replaceAll('&', '&amp;')
        .replaceAll('<', '&lt;')
        .replaceAll('>', '&gt;')
        .replaceAll('"', '&quot;');
}

function hexToBytes(text) {
    const clean = text.replace(/0x/gi, '').replace(/[^0-9a-fA-F]/g, '');
    if (clean.length % 2 !== 0) {
        throw new Error('十六进制字符数量必须是偶数');
    }
    const out = new Uint8Array(clean.length / 2);
    for (let i = 0; i < out.length; i++) {
        out[i] = parseInt(clean.slice(i * 2, i * 2 + 2), 16);
    }
    return out;
}

function bytesToSpacedHex(bytes) {
    return Array.from(bytes, (b) => b.toString(16).padStart(2, '0').toUpperCase()).join(' ');
}

function formatEdid(bytes) {
    const lines = [];
    for (let offset = 0; offset < 256; offset += 16) {
        lines.push(bytesToSpacedHex(bytes.subarray(offset, offset + 16)));
    }
    return lines.join('\n');
}

function parseHexByte(text, fieldName) {
    const clean = String(text).trim().replace(/^0x/i, '');
    if (!/^[0-9a-fA-F]{1,2}$/.test(clean)) {
        throw new Error(fieldName + ' 必须是 1~2 位十六进制');
    }
    return parseInt(clean, 16);
}

function parseHexWord(text, fieldName) {
    const clean = String(text).trim().replace(/^0x/i, '');
    if (!/^[0-9a-fA-F]{1,4}$/.test(clean)) {
        throw new Error(fieldName + ' 必须是 1~4 位十六进制');
    }
    return parseInt(clean, 16);
}

function parseHexDword(text, fieldName) {
    const clean = String(text).trim().replace(/^0x/i, '');
    if (!/^[0-9a-fA-F]{1,8}$/.test(clean)) {
        throw new Error(fieldName + ' 必须是 1~8 位十六进制');
    }
    return parseInt(clean, 16) >>> 0;
}

function parseIntegerField(input, fieldName, minimum, maximum) {
    if (input.value.trim() === '' || !/^\d+$/.test(input.value.trim())) {
        throw new Error(fieldName + ' 必须是整数');
    }
    const value = Number(input.value.trim());
    if (!Number.isFinite(value) || value < minimum || value > maximum) {
        throw new Error(`${fieldName} 必须在 ${minimum}~${maximum} 之间`);
    }
    return value;
}

function decodeManufacturer(b0, b1) {
    const word = (b0 << 8) | b1;
    return [10, 5, 0].map((shift) => {
        const code = (word >> shift) & 0x1F;
        return code >= 1 && code <= 26 ? String.fromCharCode(64 + code) : '?';
    }).join('');
}

function encodeManufacturer(text) {
    const value = String(text).trim().toUpperCase();
    if (!/^[A-Z]{3}$/.test(value)) {
        throw new Error('厂商 PNP ID 必须是 3 个字母');
    }
    const word =
        ((value.charCodeAt(0) - 64) << 10) |
        ((value.charCodeAt(1) - 64) << 5) |
        (value.charCodeAt(2) - 64);
    return word & 0x7FFF;
}

function findDescriptor(bytes, tag) {
    for (let offset = 54; offset <= 108; offset += 18) {
        if (bytes[offset] === 0 && bytes[offset + 1] === 0 &&
            bytes[offset + 2] === 0 && bytes[offset + 3] === tag) {
            return offset;
        }
    }
    return -1;
}

function decodeDescriptorText(bytes, offset) {
    let text = '';
    for (let i = 0; i < 13; i++) {
        const value = bytes[offset + 5 + i];
        if (value === 0x0A || value === 0x00) {
            break;
        }
        text += (value >= 32 && value < 127) ? String.fromCharCode(value) : '?';
    }
    return text.trimEnd();
}

function encodeDescriptorText(bytes, offset, rawText) {
    const text = String(rawText).slice(0, 13);
    for (let i = 0; i < 13; i++) {
        bytes[offset + 5 + i] = 0x20;
    }
    for (let i = 0; i < text.length; i++) {
        bytes[offset + 5 + i] = text.charCodeAt(i) & 0x7F;
    }
    if (text.length < 13) {
        bytes[offset + 5 + text.length] = 0x0A;
    }
}

function checksum(bytes, blockOffset) {
    let sum = 0;
    for (let i = 0; i < 128; i++) {
        sum += bytes[blockOffset + i];
    }
    return sum & 0xFF;
}

function fixChecksums(bytes) {
    for (const offset of [0, 128]) {
        let sum = 0;
        for (let i = 0; i < 127; i++) {
            sum += bytes[offset + i];
        }
        bytes[offset + 127] = (256 - (sum & 0xFF)) & 0xFF;
    }
}

function edidChecksumsValid(bytes) {
    return checksum(bytes, 0) === 0 && checksum(bytes, 128) === 0;
}

function parseEdid(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const nameOffset = findDescriptor(bytes, 0xFC);
    const serialOffset = findDescriptor(bytes, 0xFF);
    const ctaRevision = bytes[128] === 0x02 ? bytes[129] : null;
    return {
        headerValid: bytes[0] === 0x00 && bytes[1] === 0xFF && bytes[2] === 0xFF &&
            bytes[3] === 0xFF && bytes[4] === 0xFF && bytes[5] === 0xFF &&
            bytes[6] === 0xFF && bytes[7] === 0x00,
        mfg: decodeManufacturer(bytes[8], bytes[9]),
        product: view.getUint16(10, true),
        serial: view.getUint32(12, true),
        week: bytes[16],
        year: 1990 + bytes[17],
        version: `${bytes[18]}.${bytes[19]}`,
        videoInput: bytes[20],
        widthCm: bytes[21],
        heightCm: bytes[22],
        gamma: bytes[23] === 0xFF ? null : (bytes[23] + 100) / 100,
        extensionCount: bytes[126],
        block0Sum: checksum(bytes, 0),
        block1Sum: checksum(bytes, 128),
        name: nameOffset >= 0 ? decodeDescriptorText(bytes, nameOffset) : '',
        serialText: serialOffset >= 0 ? decodeDescriptorText(bytes, serialOffset) : '',
        ctaRevision,
        ctaDtdOffset: bytes[128] === 0x02 ? bytes[130] : null
    };
}

function updatePill(element, ok, text) {
    element.textContent = text;
    element.className = 'pill ' + (ok ? 'ok' : 'bad');
}

function setEdidValidation(text, kind) {
    el.edidValidation.textContent = text;
    el.edidValidation.className = 'validation-text' + (kind ? ' ' + kind : '');
}

function updateQuickFields(info) {
    el.fMfg.value = info.mfg.replaceAll('?', '');
    el.fProduct.value = info.product.toString(16).padStart(4, '0').toUpperCase();
    el.fSerial.value = info.serial.toString(16).padStart(8, '0').toUpperCase();
    el.fWeek.value = info.week;
    el.fYear.value = info.year;
    const nameOffset = findDescriptor(state.edid, 0xFC);
    const serialOffset = findDescriptor(state.edid, 0xFF);
    el.fName.disabled = nameOffset < 0;
    el.fSerialText.disabled = serialOffset < 0;
    el.fName.value = nameOffset >= 0 ? info.name : '';
    el.fSerialText.value = serialOffset >= 0 ? info.serialText : '';
}

function updateEdidSummary(info, bytes) {
    const rows = [
        ['厂商 PNP ID', info.mfg],
        ['产品码', `0x${info.product.toString(16).padStart(4, '0').toUpperCase()} (${info.product})`],
        ['序列号数值', `0x${info.serial.toString(16).padStart(8, '0').toUpperCase()} (${info.serial})`],
        ['生产周 / 年', `${info.week} / ${info.year}`],
        ['EDID 版本', info.version],
        ['视频输入', `0x${info.videoInput.toString(16).padStart(2, '0').toUpperCase()}`],
        ['基础尺寸', `${info.widthCm} × ${info.heightCm} cm`],
        ['Gamma', info.gamma === null ? '由扩展块定义' : info.gamma.toFixed(2)],
        ['扩展块数量', info.extensionCount],
        ['CTA Revision', info.ctaRevision === null ? '—' : info.ctaRevision],
        ['CTA DTD 偏移', info.ctaDtdOffset === null ? '—' : `0x${info.ctaDtdOffset.toString(16).padStart(2, '0').toUpperCase()}`],
        ['产品名称 (0xFC)', info.name || '（无）'],
        ['序列号字符串 (0xFF)', info.serialText || '（无）'],
        ['Block 0 校验和', `0x${info.block0Sum.toString(16).padStart(2, '0').toUpperCase()} / stored 0x${bytes[127].toString(16).padStart(2, '0').toUpperCase()}`],
        ['Block 1 校验和', `0x${info.block1Sum.toString(16).padStart(2, '0').toUpperCase()} / stored 0x${bytes[255].toString(16).padStart(2, '0').toUpperCase()}`]
    ];
    el.edidSummary.innerHTML = rows.map(([key, value]) =>
        `<div class="summary-row"><span>${escapeHtml(key)}</span><strong>${escapeHtml(value)}</strong></div>`
    ).join('');
}

function updateEdidUi(rewriteTextarea) {
    if (state.edid.length !== 256) {
        setEdidValidation('EDID 必须是 256 字节', 'error');
        return;
    }
    if (rewriteTextarea) {
        el.edidHex.value = formatEdid(state.edid);
    }

    const info = parseEdid(state.edid);
    const block0Ok = info.block0Sum === 0;
    const block1Ok = info.block1Sum === 0;
    el.edidHeaderStatus.textContent = info.headerValid ? '有效' : '无效';
    el.edidHeaderStatus.className = 'pill ' + (info.headerValid ? 'ok' : 'bad');
    updatePill(el.checksum0Status, block0Ok, block0Ok ? '0x00 有效' : `0x${info.block0Sum.toString(16).padStart(2, '0').toUpperCase()} 无效`);
    updatePill(el.checksum1Status, block1Ok, block1Ok ? '0x00 有效' : `0x${info.block1Sum.toString(16).padStart(2, '0').toUpperCase()} 无效`);
    el.edidExtCount.textContent = String(info.extensionCount);
    updateQuickFields(info);
    updateEdidSummary(info, state.edid);

    el.deviceSummary.textContent = info.name
        ? `${info.name} · ${info.version} · 256 B`
        : `${info.mfg}${info.product.toString(16).toUpperCase()} · ${info.version} · 256 B`;

    if (!block0Ok || !block1Ok) {
        setEdidValidation('256 字节 · 校验和需要修复', 'error');
    } else if (!info.headerValid) {
        setEdidValidation('256 字节 · EDID 头无效', 'error');
    } else {
        setEdidValidation('256 字节 · 结构和校验和正常', 'ok');
    }
}

function setEdid(bytes, rewriteTextarea) {
    if (bytes.length !== 256) {
        throw new Error('EDID 必须是 256 字节');
    }
    state.edid = new Uint8Array(bytes);
    state.edidTextValid = true;
    updateEdidUi(rewriteTextarea);
}

function parseEdidTextarea() {
    const bytes = hexToBytes(el.edidHex.value);
    if (bytes.length !== 256) {
        throw new Error(`EDID 文本解析出 ${bytes.length} 字节，应为 256 字节`);
    }
    return bytes;
}

function updateCapsUi() {
    const text = el.fCaps.value;
    el.capsCount.textContent = `${text.length} / ${CAPS_SIZE}`;
    const nonAscii = /[^\x20-\x7E]/.test(text);
    if (text.length > CAPS_SIZE) {
        el.capsWarning.textContent = '超过 512 字节';
        el.capsWarning.style.color = 'var(--danger)';
    } else if (nonAscii) {
        el.capsWarning.textContent = '能力字符串只能使用 ASCII 字符';
        el.capsWarning.style.color = 'var(--danger)';
    } else if (!/vcp\s*\([^)]*10/.test(text) || !/vcp\s*\([^)]*12/.test(text)) {
        el.capsWarning.textContent = '未同时声明 vcp(10 12)，Twinkle Tray 可能只显示部分功能';
        el.capsWarning.style.color = 'var(--warn)';
    } else {
        el.capsWarning.textContent = '建议至少声明 vcp(10 12)。';
        el.capsWarning.style.color = '';
    }
}

function updateBksvBalance() {
    try {
        const bytes = hexToBytes(el.fBksv.value);
        if (bytes.length !== 5) {
            throw new Error('BKSV 必须是 5 字节');
        }
        let ones = 0;
        for (const b of bytes) {
            let v = b;
            while (v) {
                ones += v & 1;
                v >>= 1;
            }
        }
        const ok = ones === 20;
        el.bksvBalance.textContent = `BKSV 位统计：${ones} 个 1 / ${40 - ones} 个 0 ${ok ? '（平衡）' : '（不平衡，主机可能拒绝）'}`;
        el.bksvBalance.style.color = ok ? 'var(--ok)' : 'var(--warn)';
    } catch (error) {
        el.bksvBalance.textContent = error.message;
        el.bksvBalance.style.color = 'var(--danger)';
    }
}

function renderVcpTable(entries) {
    if (!entries || entries.length === 0) {
        el.vcpTableBody.innerHTML = '<tr><td colspan="6" class="empty-vcp">当前没有额外 VCP 条目，只有亮度 0x10 和对比度 0x12。</td></tr>';
        return;
    }
    el.vcpTableBody.innerHTML = entries.map((entry, index) => {
        const code = clamp(Number(entry.code) || 0, 0, 255);
        const name = VCP_NAMES[code] || '厂商/未知 VCP';
        return `<tr data-row="${index}">
            <td><input class="code-input" data-field="code" maxlength="2" value="${code.toString(16).padStart(2, '0').toUpperCase()}"></td>
            <td><select class="type-input" data-field="type">
                <option value="0"${entry.type === 0 ? ' selected' : ''}>0 动作</option>
                <option value="1"${entry.type !== 0 ? ' selected' : ''}>1 数值</option>
            </select></td>
            <td><input class="num-input" data-field="maximum" type="number" min="0" max="65535" value="${entry.maximum}"></td>
            <td><input class="num-input" data-field="current" type="number" min="0" max="65535" value="${entry.current}"></td>
            <td class="vcp-name">${escapeHtml(name)}</td>
            <td><button class="btn btn-small btn-ghost vcp-remove" data-action="remove">删除</button></td>
        </tr>`;
    }).join('');
}

function collectVcpTable() {
    const rows = el.vcpTableBody.querySelectorAll('tr[data-row]');
    const entries = [];
    const seen = new Set();
    for (const row of rows) {
        const codeInput = row.querySelector('[data-field="code"]');
        if (!codeInput) {
            continue;
        }
        const code = parseHexByte(codeInput.value, 'VCP 代码');
        if (code === 0x10 || code === 0x12) {
            throw new Error('0x10 亮度和 0x12 对比度由上方的亮度/对比度字段控制，不要在 VCP 表中重复添加');
        }
        if (seen.has(code)) {
            throw new Error(`VCP 代码 0x${code.toString(16).padStart(2, '0').toUpperCase()} 重复`);
        }
        seen.add(code);
        const type = Number(row.querySelector('[data-field="type"]').value) === 0 ? 0 : 1;
        const maximum = parseIntegerField(row.querySelector('[data-field="maximum"]'), `VCP 0x${code.toString(16).padStart(2, '0').toUpperCase()} 最大值`, 0, 65535);
        const current = parseIntegerField(row.querySelector('[data-field="current"]'), `VCP 0x${code.toString(16).padStart(2, '0').toUpperCase()} 当前值`, 0, 65535);
        if (current > maximum) {
            throw new Error(`VCP 0x${code.toString(16).padStart(2, '0').toUpperCase()} 当前值不能大于最大值`);
        }
        entries.push({ code, type, current, maximum });
        if (entries.length > VCP_MAX) {
            throw new Error(`VCP 条目不能超过 ${VCP_MAX} 个`);
        }
    }
    return entries;
}

function extractVcpCodesFromCapabilities(text) {
    const marker = text.indexOf('vcp(');
    if (marker < 0) {
        return [];
    }
    const start = marker + 4;
    let depth = 1;
    let end = -1;
    for (let i = start; i < text.length; i++) {
        if (text[i] === '(') {
            depth++;
        } else if (text[i] === ')') {
            depth--;
            if (depth === 0) {
                end = i;
                break;
            }
        }
    }
    if (end < 0) {
        return [];
    }
    const inside = text.slice(start, end);
    const tokens = [];
    let current = '';
    depth = 0;
    for (const ch of inside) {
        if (ch === '(') {
            depth++;
            current += ch;
        } else if (ch === ')') {
            depth--;
            current += ch;
        } else if (/\s/.test(ch) && depth === 0) {
            if (current) {
                tokens.push(current);
                current = '';
            }
        } else {
            current += ch;
        }
    }
    if (current) {
        tokens.push(current);
    }
    const codes = [];
    for (const token of tokens) {
        const match = /^([0-9a-fA-F]{1,2})(?:\(|$)/.exec(token);
        if (match) {
            codes.push(parseInt(match[1], 16));
        }
    }
    return codes;
}

function buildVcpEntriesFromCapabilities(text, existing) {
    const entries = existing.slice();
    const seen = new Set(entries.map((entry) => entry.code));
    for (const code of extractVcpCodesFromCapabilities(text)) {
        if (code === 0x10 || code === 0x12 || seen.has(code)) {
            continue;
        }
        let entry = { code, type: 1, current: 50, maximum: 100 };
        if ([0x04, 0x05, 0x08].includes(code)) {
            entry = { code, type: 0, current: 0, maximum: 1 };
        } else if (code === 0x60) {
            entry = { code, type: 1, current: 15, maximum: 18 };
        } else if (code === 0xD6) {
            entry = { code, type: 1, current: 1, maximum: 5 };
        } else if (code === 0xE6) {
            entry = { code, type: 1, current: 0, maximum: 0 };
        }
        entries.push(entry);
        seen.add(code);
        if (entries.length >= VCP_MAX) {
            break;
        }
    }
    return entries;
}

function makeDefaultConfig() {
    return {
        brightness: 50,
        brightness_max: 100,
        contrast: 50,
        contrast_max: 100,
        hdcp_bksv: new Uint8Array([0x0E, 0xAD, 0xC8, 0xC5, 0x8F]),
        hdcp_bcaps: 0x81,
        hdcp2_version: 0x04,
        scdc_sink_version: 0x01,
        scdc_tmds_default: 0x00,
        scdc_config0_default: 0x00,
        caps: DEFAULT_CAPS,
        edid: hexToBytes(DEFAULT_EDID_HEX),
        vcp_entries: [
            { code: 0x02, type: 1, current: 2, maximum: 2 },
            { code: 0x04, type: 0, current: 0, maximum: 1 },
            { code: 0x05, type: 0, current: 0, maximum: 1 },
            { code: 0x08, type: 0, current: 0, maximum: 1 },
            { code: 0x14, type: 1, current: 6, maximum: 11 },
            { code: 0x16, type: 1, current: 50, maximum: 100 },
            { code: 0x18, type: 1, current: 50, maximum: 100 },
            { code: 0x1A, type: 1, current: 50, maximum: 100 },
            { code: 0x52, type: 1, current: 50, maximum: 100 },
            { code: 0x60, type: 1, current: 15, maximum: 18 },
            { code: 0x62, type: 1, current: 100, maximum: 100 },
            { code: 0x6C, type: 1, current: 80, maximum: 100 },
            { code: 0x6E, type: 1, current: 80, maximum: 100 },
            { code: 0x70, type: 1, current: 80, maximum: 100 },
            { code: 0xCC, type: 1, current: 13, maximum: 30 },
            { code: 0xD6, type: 1, current: 1, maximum: 5 },
            { code: 0xDF, type: 1, current: 514, maximum: 65535 },
            { code: 0xE6, type: 1, current: 0, maximum: 0 }
        ]
    };
}

function packConfig(config) {
    const buffer = new ArrayBuffer(CONFIG_SIZE);
    const bytes = new Uint8Array(buffer);
    const view = new DataView(buffer);
    const caps = String(config.caps);
    if (caps.length > CAPS_SIZE) {
        throw new Error('能力字符串不能超过 512 字节');
    }
    if (/[^\x20-\x7E]/.test(caps)) {
        throw new Error('能力字符串只能使用 ASCII 字符');
    }
    if (config.edid.length !== EDID_SIZE) {
        throw new Error('EDID 必须是 256 字节');
    }
    if (!Array.isArray(config.vcp_entries) || config.vcp_entries.length > VCP_MAX) {
        throw new Error(`VCP 条目必须是数组且不超过 ${VCP_MAX} 个`);
    }
    view.setUint32(0, CONFIG_MAGIC, true);
    view.setUint16(4, config.brightness, true);
    view.setUint16(6, config.brightness_max, true);
    view.setUint16(8, config.contrast, true);
    view.setUint16(10, config.contrast_max, true);
    for (let i = 0; i < 5; i++) {
        bytes[12 + i] = config.hdcp_bksv[i];
    }
    bytes[17] = config.hdcp_bcaps;
    bytes[18] = config.hdcp2_version;
    bytes[19] = config.scdc_sink_version;
    bytes[20] = config.scdc_tmds_default;
    bytes[21] = config.scdc_config0_default;
    view.setUint16(22, caps.length, true);
    bytes[24] = config.vcp_entries.length;
    bytes[25] = 0;
    bytes[26] = 0;
    bytes[27] = 0;
    for (let i = 0; i < caps.length; i++) {
        bytes[CAPS_OFFSET + i] = caps.charCodeAt(i) & 0x7F;
    }
    bytes.set(config.edid, EDID_OFFSET);
    for (let i = 0; i < config.vcp_entries.length; i++) {
        const entry = config.vcp_entries[i];
        const offset = VCP_OFFSET + i * 6;
        bytes[offset] = entry.code & 0xFF;
        bytes[offset + 1] = entry.type & 0xFF;
        view.setUint16(offset + 2, entry.current, true);
        view.setUint16(offset + 4, entry.maximum, true);
    }
    return bytes;
}

function unpackConfig(bytes) {
    if (bytes.length !== CONFIG_SIZE) {
        throw new Error(`配置长度是 ${bytes.length}，应为 ${CONFIG_SIZE}`);
    }
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    if (view.getUint32(0, true) !== CONFIG_MAGIC) {
        throw new Error('配置 magic 不匹配');
    }
    const capsLength = view.getUint16(22, true);
    if (capsLength > CAPS_SIZE) {
        throw new Error('能力字符串长度无效');
    }
    const vcpCount = bytes[24];
    if (vcpCount > VCP_MAX) {
        throw new Error('VCP 条目数量无效');
    }
    const vcpEntries = [];
    for (let i = 0; i < vcpCount; i++) {
        const offset = VCP_OFFSET + i * 6;
        vcpEntries.push({
            code: bytes[offset],
            type: bytes[offset + 1],
            current: view.getUint16(offset + 2, true),
            maximum: view.getUint16(offset + 4, true)
        });
    }
    return {
        brightness: view.getUint16(4, true),
        brightness_max: view.getUint16(6, true),
        contrast: view.getUint16(8, true),
        contrast_max: view.getUint16(10, true),
        hdcp_bksv: bytes.slice(12, 17),
        hdcp_bcaps: bytes[17],
        hdcp2_version: bytes[18],
        scdc_sink_version: bytes[19],
        scdc_tmds_default: bytes[20],
        scdc_config0_default: bytes[21],
        caps_len: capsLength,
        caps: ascii(bytes.slice(CAPS_OFFSET, CAPS_OFFSET + capsLength)),
        edid: bytes.slice(EDID_OFFSET, EDID_OFFSET + 256),
        vcp_entries: vcpEntries
    };
}

function applyConfigToForm(config, sourceLabel, sourceKind) {
    el.fBrightness.value = config.brightness;
    el.fBrightnessMax.value = config.brightness_max;
    el.fContrast.value = config.contrast;
    el.fContrastMax.value = config.contrast_max;
    el.fCaps.value = config.caps;
    el.fBksv.value = bytesToSpacedHex(config.hdcp_bksv);
    el.fBcaps.value = config.hdcp_bcaps.toString(16).padStart(2, '0').toUpperCase();
    el.fHdcp2.value = config.hdcp2_version.toString(16).padStart(2, '0').toUpperCase();
    el.fScdcSink.value = config.scdc_sink_version.toString(16).padStart(2, '0').toUpperCase();
    el.fScdcTmds.value = config.scdc_tmds_default.toString(16).padStart(2, '0').toUpperCase();
    el.fScdcCfg0.value = config.scdc_config0_default.toString(16).padStart(2, '0').toUpperCase();
    renderVcpTable(config.vcp_entries || []);
    setEdid(config.edid, true);
    updateCapsUi();
    updateBksvBalance();
    setSourceBadge(sourceLabel, sourceKind);
}

function collectConfig() {
    const edid = parseEdidTextarea();
    const brightnessMax = parseIntegerField(el.fBrightnessMax, '最大亮度', 1, 65535);
    const contrastMax = parseIntegerField(el.fContrastMax, '最大对比度', 1, 65535);
    const brightness = parseIntegerField(el.fBrightness, '当前亮度', 0, brightnessMax);
    const contrast = parseIntegerField(el.fContrast, '当前对比度', 0, contrastMax);
    const caps = el.fCaps.value;
    if (caps.length > CAPS_SIZE) {
        throw new Error('能力字符串不能超过 512 字节');
    }
    if (/[^\x20-\x7E]/.test(caps)) {
        throw new Error('能力字符串只能使用 ASCII 字符');
    }
    const bksv = hexToBytes(el.fBksv.value);
    if (bksv.length !== 5) {
        throw new Error('BKSV 必须是 5 字节');
    }
    const vcpEntries = collectVcpTable();
    return {
        brightness,
        brightness_max: brightnessMax,
        contrast,
        contrast_max: contrastMax,
        hdcp_bksv: bksv,
        hdcp_bcaps: parseHexByte(el.fBcaps.value, 'BCAPS'),
        hdcp2_version: parseHexByte(el.fHdcp2.value, 'HDCP2Version'),
        scdc_sink_version: parseHexByte(el.fScdcSink.value, 'SCDC Sink Version'),
        scdc_tmds_default: parseHexByte(el.fScdcTmds.value, 'TMDS_CONFIG 默认值'),
        scdc_config0_default: parseHexByte(el.fScdcCfg0.value, 'CONFIG_0 默认值'),
        caps,
        edid,
        vcp_entries: vcpEntries
    };
}

function setSourceBadge(text, kind) {
    el.sourceBadge.textContent = text;
    el.sourceBadge.className = 'badge ' + (kind === 'ok' ? 'badge-ok' : kind === 'warn' ? 'badge-warn' : 'badge-muted');
}

function showToast(message, kind) {
    el.toast.textContent = message;
    el.toast.className = 'toast ' + (kind || '');
    el.toast.hidden = false;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
        el.toast.hidden = true;
    }, 3600);
}

function appendLog(text) {
    const stamp = new Date().toLocaleTimeString('zh-CN', { hour12: false });
    el.logOutput.textContent += `[${stamp}] ${text}\n`;
    if (el.logOutput.textContent.length > 40000) {
        el.logOutput.textContent = el.logOutput.textContent.slice(-32000);
    }
    el.logOutput.scrollTop = el.logOutput.scrollHeight;
}

class DeviceClient {
    constructor() {
        this.port = null;
        this.reader = null;
        this.writer = null;
        this.connected = false;
        this.closing = false;
        this.rx = [];
        this.pending = null;
        this.onDisconnect = null;
    }

    async connect() {
        if (!navigator.serial) {
            throw new Error('当前浏览器不支持 Web Serial，请使用 Chrome 或 Edge');
        }
        if (this.connected) {
            return;
        }
        const port = await navigator.serial.requestPort();
        await port.open({
            baudRate: 115200,
            dataBits: 8,
            stopBits: 1,
            parity: 'none',
            flowControl: 'none',
            bufferSize: 4096
        });
        this.port = port;
        this.writer = port.writable.getWriter();
        this.reader = port.readable.getReader();
        this.rx = [];
        this.pending = null;
        this.closing = false;
        this.connected = true;
        this._readLoop();
    }

    async disconnect() {
        this.closing = true;
        this.connected = false;
        this._rejectPending(new Error('串口已断开'));
        try {
            if (this.reader) {
                await this.reader.cancel();
            }
        } catch (_) { /* ignore */ }
        try {
            if (this.reader) {
                this.reader.releaseLock();
            }
        } catch (_) { /* ignore */ }
        try {
            if (this.writer) {
                await this.writer.close();
            }
        } catch (_) { /* ignore */ }
        try {
            if (this.port) {
                await this.port.close();
            }
        } catch (_) { /* ignore */ }
        this.reader = null;
        this.writer = null;
        this.port = null;
    }

    _rejectPending(error) {
        if (this.pending) {
            clearTimeout(this.pending.timer);
            const pending = this.pending;
            this.pending = null;
            pending.reject(error);
        }
    }

    async _readLoop() {
        let disconnectExpected = false;
        try {
            while (true) {
                const { value, done } = await this.reader.read();
                if (done) {
                    break;
                }
                this._feed(value);
            }
        } catch (error) {
            if (!this.closing) {
                this._rejectPending(new Error('串口读取失败: ' + error.message));
            }
        } finally {
            disconnectExpected = this.closing;
            if (this.connected) {
                this.connected = false;
                this._rejectPending(new Error('串口已断开'));
                if (!disconnectExpected && this.onDisconnect) {
                    this.onDisconnect();
                }
            }
        }
    }

    _feed(chunk) {
        for (let i = 0; i < chunk.length; i++) {
            this.rx.push(chunk[i]);
        }
        while (this.rx.length >= 2) {
            const start = this.rx.indexOf(0xAA);
            if (start < 0) {
                this.rx = [];
                return;
            }
            if (start > 0) {
                this.rx.splice(0, start);
            }
            if (this.rx.length < 2) {
                return;
            }
            if (this.rx[1] !== 0x55) {
                this.rx.shift();
                continue;
            }
            if (this.rx.length < 5) {
                return;
            }
            const payloadLength = this.rx[3] | (this.rx[4] << 8);
            if (payloadLength > P.MAX_PAYLOAD) {
                this.rx.shift();
                continue;
            }
            const total = 7 + payloadLength;
            if (this.rx.length < total) {
                return;
            }
            const frame = new Uint8Array(this.rx.slice(0, total));
            const receivedCrc = frame[5 + payloadLength] | (frame[6 + payloadLength] << 8);
            const calculatedCrc = P.crc16(frame.subarray(2, 5 + payloadLength));
            if (receivedCrc !== calculatedCrc) {
                appendLog(`RX CRC 错误: ${P.toHex(frame, 64)}`);
                this.rx.shift();
                continue;
            }
            this.rx.splice(0, total);
            this._handleFrame(frame);
        }
    }

    _handleFrame(frame) {
        const command = frame[2];
        const payloadLength = frame[3] | (frame[4] << 8);
        const payload = frame.slice(5, 5 + payloadLength);
        appendLog(`RX ${P.toHex(frame, 80)}`);
        if (!this.pending) {
            appendLog(`收到未请求的响应 0x${command.toString(16).padStart(2, '0').toUpperCase()}`);
            return;
        }
        if (command !== (this.pending.command | P.RESPONSE_FLAG)) {
            appendLog(`响应命令不匹配: 期望 0x${(this.pending.command | P.RESPONSE_FLAG).toString(16).toUpperCase()}，实际 0x${command.toString(16).toUpperCase()}`);
            return;
        }
        clearTimeout(this.pending.timer);
        const pending = this.pending;
        this.pending = null;
        pending.resolve({
            command,
            status: payload[0],
            data: payload.slice(1)
        });
    }

    send(command, payload, timeout = 1800) {
        if (!this.connected) {
            return Promise.reject(new Error('未连接串口'));
        }
        if (this.pending) {
            return Promise.reject(new Error('设备忙，等待上一条命令完成'));
        }
        const frame = P.buildFrame(command, payload || new Uint8Array(0));
        appendLog(`TX ${P.toHex(frame, 80)}`);
        return new Promise((resolve, reject) => {
            const timer = setTimeout(() => {
                if (this.pending) {
                    this.pending = null;
                    reject(new Error('设备响应超时'));
                }
            }, timeout);
            this.pending = { command, resolve, reject, timer };
            this.writer.write(frame).catch((error) => {
                if (this.pending && this.pending.command === command) {
                    clearTimeout(timer);
                    this.pending = null;
                    reject(new Error('串口写入失败: ' + error.message));
                }
            });
        });
    }
}

const client = new DeviceClient();
client.onDisconnect = () => {
    setConnectedUi(false);
    showToast('串口已断开', 'warn');
};

function setConnectedUi(connected) {
    el.connectionDot.classList.toggle('online', connected);
    el.connectionLabel.textContent = connected ? '已连接' : '未连接';
    el.connectionDetail.textContent = connected ? 'Web Serial · 115200 8N1' : 'Web Serial · 115200 8N1';
    el.btnConnect.hidden = connected;
    el.btnDisconnect.hidden = !connected;
    el.infoLink.textContent = connected ? '已连接 · 115200 8N1' : '未连接';
    document.querySelectorAll('.requires-conn').forEach((button) => {
        button.disabled = !connected;
    });
    el.footerHint.textContent = connected
        ? '已连接：可读取配置、写入 RAM 或保存到 Flash。'
        : '连接设备后可读取或写入配置。';
}

function statusError(result) {
    const text = STATUS_TEXT[result.status] || `未知状态 (${result.status})`;
    const error = new Error(text);
    error.result = result;
    return error;
}

function updateInfo(info) {
    el.infoProtocol.textContent = `v${info.protocol}`;
    el.infoFirmware.textContent = `${info.major}.${info.minor}`;
    el.infoConfigSize.textContent = `${info.configSize} 字节`;
    el.infoSlot.textContent = info.slot === 0xFF ? '未保存（默认）' : (info.slot === 0 ? 'A (0x0800E000)' : 'B (0x0800F000)');
    el.infoSeq.textContent = String(info.sequence);
    el.infoSource.textContent = info.fromFlash ? 'Flash 已保存配置' : '内置默认配置';
    if (typeof info.scdcAttempts === 'number') {
        el.infoScDC.textContent = `${info.scdcSuccesses} / ${info.scdcAttempts} 次成功`;
        if (info.scdcAttempts === 0) {
            el.infoScDCLast.textContent = '尚未触发（GPU 未写 0x54）';
        } else if (info.scdcLastResult === 1) {
            el.infoScDCLast.textContent = '最近一次成功';
        } else if (info.scdcLastResult === 2) {
            const detail = (typeof info.scdcLastError === 'number')
                ? (SCDC_ERROR_TEXT[info.scdcLastError] || '未知错误')
                : '无应答或总线错误';
            el.infoScDCLast.textContent = '最近失败：' + detail;
        } else {
            el.infoScDCLast.textContent = '正在转发…';
        }
        if (typeof info.scdcLevels === 'number') {
            const scl = (info.scdcLevels & 0x01) ? '高' : '低';
            const sda = (info.scdcLevels & 0x02) ? '高' : '低';
            el.infoScDCLevels.textContent = `SCL ${scl} / SDA ${sda}`;
        } else {
            el.infoScDCLevels.textContent = '旧固件不支持';
        }
    } else {
        el.infoScDC.textContent = '旧固件不支持';
        el.infoScDCLast.textContent = '—';
        el.infoScDCLevels.textContent = '—';
    }
    el.infoLink.textContent = '已连接 · 115200 8N1';
    setSourceBadge(info.fromFlash ? 'Flash 配置' : '内置默认', info.fromFlash ? 'ok' : 'muted');
}

async function getInfo() {
    const result = await client.send(CMD.GET_INFO, new Uint8Array(0), 1500);
    if (result.status !== 0) {
        throw statusError(result);
    }
    const d = result.data;
    const info = {
        protocol: d[0],
        major: d[1],
        minor: d[2],
        configSize: d[3] | (d[4] << 8),
        slot: d[5],
        sequence: (d[6] | (d[7] << 8) | (d[8] << 16) | (d[9] << 24)) >>> 0,
        fromFlash: d[10] !== 0
    };
    if (d.length >= 16) {
        info.scdcAttempts = d[11] | (d[12] << 8);
        info.scdcSuccesses = d[13] | (d[14] << 8);
        info.scdcLastResult = d[15];
        if (d.length >= 18) {
            info.scdcLastError = d[16];
            info.scdcLevels = d[17];
        }
    }
    updateInfo(info);
    el.infoState.textContent = '设备信息已刷新';
    return info;
}

async function readConfig() {
    el.infoState.textContent = '正在读取配置…';
    const result = await client.send(CMD.GET_CONFIG, new Uint8Array(0), 2500);
    if (result.status !== 0) {
        throw statusError(result);
    }
    const config = unpackConfig(result.data);
    applyConfigToForm(config, '设备当前配置', 'ok');
    el.infoState.textContent = '配置已从 MCU 读取';
    showToast('已读取设备配置', 'ok');
}

async function readEdid() {
    const result = await client.send(CMD.GET_EDID, new Uint8Array(0), 2000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    setEdid(result.data, true);
    setSourceBadge('MCU 当前 EDID', 'ok');
    showToast('已读取设备 EDID', 'ok');
}

async function applyRam() {
    let config;
    try {
        config = collectConfig();
    } catch (error) {
        showToast(error.message, 'error');
        return;
    }
    if (!edidChecksumsValid(config.edid) && !window.confirm('EDID 校验和无效，仍然应用到 RAM 吗？')) {
        return;
    }
    const payload = packConfig(config);
    el.infoState.textContent = '正在写入 RAM…';
    let result = await client.send(CMD.SET_CONFIG, payload, 2500);
    if (result.status !== 0) {
        throw statusError(result);
    }
    result = await client.send(CMD.HPD_PULSE, new Uint8Array(0), 5000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    setSourceBadge('RAM（未保存 Flash）', 'warn');
    el.infoState.textContent = '已写入 RAM，并已脉冲 HPD';
    showToast('已应用到 RAM，主机将通过 HPD 重新读取', 'ok');
}

async function saveFlash() {
    let config;
    try {
        config = collectConfig();
    } catch (error) {
        showToast(error.message, 'error');
        return;
    }
    if (!edidChecksumsValid(config.edid) && !window.confirm('EDID 校验和无效，仍然保存到 Flash 吗？')) {
        return;
    }
    const payload = packConfig(config);
    el.infoState.textContent = '正在写入 RAM 并保存 Flash…';
    let result = await client.send(CMD.SET_CONFIG, payload, 2500);
    if (result.status !== 0) {
        throw statusError(result);
    }
    result = await client.send(CMD.SAVE_CONFIG, new Uint8Array(0), 7000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    setSourceBadge('Flash 已保存', 'ok');
    el.infoState.textContent = '已保存到 Flash，HPD 已重新触发';
    showToast('配置已保存到 MCU 内部 Flash，断电不丢失', 'ok');
    await getInfo();
}

async function loadFlash() {
    el.infoState.textContent = '正在从 Flash 加载…';
    const result = await client.send(CMD.LOAD_CONFIG, new Uint8Array(0), 7000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    await readConfig();
    await getInfo();
    el.infoState.textContent = '已从 Flash 加载并脉冲 HPD';
    showToast('已从 Flash 重新加载配置', 'ok');
}

async function loadDefaultsToForm() {
    const result = await client.send(CMD.GET_DEFAULT_CONFIG, new Uint8Array(0), 2000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    const config = unpackConfig(result.data);
    applyConfigToForm(config, '内置默认（未写入）', 'muted');
    el.infoState.textContent = '已载入内置默认到表单';
    showToast('已载入内置默认配置到表单，尚未写入设备', 'warn');
}

async function hpdPulse() {
    const result = await client.send(CMD.HPD_PULSE, new Uint8Array(0), 5000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    el.infoState.textContent = 'HPD 已脉冲 100 ms';
    showToast('HPD 已脉冲，主机将重新读取 EDID', 'ok');
}

async function testDownstream() {
    if (!window.confirm('将向采集卡侧 0x54 发送 I²C 地址 0xA8 和寄存器指针 0x20，不写入寄存器值，也不脉冲 HPD。继续吗？')) {
        return;
    }
    el.infoState.textContent = '正在测试下行 I²C…';
    const result = await client.send(CMD.TEST_DOWNSTREAM, new Uint8Array(0), 3000);
    if (result.status !== 0) {
        throw statusError(result);
    }
    const code = (result.data && result.data.length > 0) ? result.data[0] : 0xFF;
    const texts = {
        0: '地址 0xA8 和寄存器指针 0x20 均 ACK，下行 I²C 正常',
        1: '地址 0xA8 无应答',
        2: '寄存器指针 0x20 无应答',
        3: '总线空闲高电平条件不满足，无法产生 START',
        4: '等待 SCL 恢复高电平超时'
    };
    const text = texts[code] || `未知测试结果 0x${code.toString(16).toUpperCase()}`;
    appendLog(`TEST 结果: ${text}`);
    await getInfo();
    el.infoState.textContent = code === 0 ? '下行 I²C 测试成功' : '下行 I²C 测试失败';
    showToast(text, code === 0 ? 'ok' : 'error');
}

async function withErrors(action, label) {
    try {
        await action();
    } catch (error) {
        appendLog(`${label}失败: ${error.message}`);
        el.infoState.textContent = `${label}失败：${error.message}`;
        showToast(`${label}失败：${error.message}`, 'error');
    }
}

function bindClick(id, handler) {
    el[id].addEventListener('click', () => withErrors(handler, el[id].textContent.trim()));
}

el.btnConnect.addEventListener('click', () => withErrors(async () => {
    await client.connect();
    setConnectedUi(true);
    appendLog('串口已连接');
    showToast('串口已连接', 'ok');
    await getInfo();
    await readConfig();
}, '连接'));

el.btnDisconnect.addEventListener('click', () => withErrors(async () => {
    await client.disconnect();
    setConnectedUi(false);
    appendLog('串口已断开');
    showToast('串口已断开', 'warn');
}, '断开'));

bindClick('btnGetInfo', getInfo);
bindClick('btnTestDownstream', testDownstream);
bindClick('btnReadConfig', readConfig);
bindClick('btnReadConfigTop', readConfig);
bindClick('btnReadEdid', readEdid);
bindClick('btnApplyRam', applyRam);
bindClick('btnSaveFlash', saveFlash);
bindClick('btnLoadFlash', loadFlash);
bindClick('btnDefaults', loadDefaultsToForm);
bindClick('btnHpdPulse', hpdPulse);

el.btnClearLog.addEventListener('click', () => {
    el.logOutput.textContent = '';
});

document.querySelectorAll('.nav-btn').forEach((button) => {
    button.addEventListener('click', () => {
        document.querySelectorAll('.nav-btn').forEach((item) => item.classList.remove('active'));
        document.querySelectorAll('.tab').forEach((tab) => tab.classList.remove('active'));
        button.classList.add('active');
        const tab = $('tab-' + button.dataset.tab);
        if (tab) {
            tab.classList.add('active');
        }
    });
});

el.edidHex.addEventListener('input', () => {
    clearTimeout(edidDebounce);
    state.edidTextValid = false;
    edidDebounce = setTimeout(() => {
        try {
            const bytes = parseEdidTextarea();
            state.edid = bytes;
            state.edidTextValid = true;
            updateEdidUi(false);
        } catch (error) {
            setEdidValidation(error.message, 'error');
        }
    }, 180);
});

el.edidHex.addEventListener('blur', () => {
    try {
        const bytes = parseEdidTextarea();
        setEdid(bytes, true);
    } catch (_) {
        /* Keep the user's text and the inline validation message. */
    }
});

el.btnEdidNormalize.addEventListener('click', () => {
    try {
        setEdid(parseEdidTextarea(), true);
        showToast('EDID 格式已整理', 'ok');
    } catch (error) {
        showToast(error.message, 'error');
    }
});

el.btnFixChecksum.addEventListener('click', () => withErrors(async () => {
    const bytes = parseEdidTextarea();
    fixChecksums(bytes);
    setEdid(bytes, true);
    showToast('两个 128 字节块的校验和已修复', 'ok');
}, '修复校验和'));

el.btnReadEdid.addEventListener('click', () => withErrors(readEdid, '读取 EDID'));

el.btnImportEdid.addEventListener('click', () => el.fileEdid.click());

el.fileEdid.addEventListener('change', () => withErrors(async () => {
    const file = el.fileEdid.files && el.fileEdid.files[0];
    if (!file) {
        return;
    }
    const buffer = await file.arrayBuffer();
    let bytes;
    if (buffer.byteLength === 256) {
        bytes = new Uint8Array(buffer);
    } else {
        bytes = hexToBytes(new TextDecoder().decode(buffer));
    }
    if (bytes.length !== 256) {
        throw new Error(`文件解析出 ${bytes.length} 字节，应为 256 字节`);
    }
    setEdid(bytes, true);
    showToast(`已导入 ${file.name}`, 'ok');
    el.fileEdid.value = '';
}, '导入 EDID'));

el.btnExportEdid.addEventListener('click', () => {
    try {
        const bytes = parseEdidTextarea();
        const blob = new Blob([bytes], { type: 'application/octet-stream' });
        const url = URL.createObjectURL(blob);
        const anchor = document.createElement('a');
        anchor.href = url;
        anchor.download = 'edid_custom_256.bin';
        document.body.appendChild(anchor);
        anchor.click();
        anchor.remove();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
        showToast('已导出 edid_custom_256.bin', 'ok');
    } catch (error) {
        showToast(error.message, 'error');
    }
});

function applyQuickFieldChange(mutator) {
    try {
        const bytes = parseEdidTextarea();
        mutator(bytes);
        fixChecksums(bytes);
        setEdid(bytes, true);
    } catch (error) {
        showToast(error.message, 'error');
        updateEdidUi(true);
    }
}

el.fMfg.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const word = encodeManufacturer(el.fMfg.value);
    bytes[8] = (word >> 8) & 0xFF;
    bytes[9] = word & 0xFF;
}));

el.fProduct.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const value = parseHexWord(el.fProduct.value, '产品码');
    bytes[10] = value & 0xFF;
    bytes[11] = (value >> 8) & 0xFF;
}));

el.fSerial.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const value = parseHexDword(el.fSerial.value, '序列号');
    bytes[12] = value & 0xFF;
    bytes[13] = (value >> 8) & 0xFF;
    bytes[14] = (value >> 16) & 0xFF;
    bytes[15] = (value >> 24) & 0xFF;
}));

el.fWeek.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    bytes[16] = clamp(parseIntegerField(el.fWeek, '生产周', 0, 255), 0, 255);
}));

el.fYear.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const year = parseIntegerField(el.fYear, '生产年份', 1990, 2245);
    bytes[17] = year - 1990;
}));

el.fName.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const offset = findDescriptor(bytes, 0xFC);
    if (offset < 0) {
        throw new Error('EDID 中没有 0xFC 产品名称描述符');
    }
    encodeDescriptorText(bytes, offset, el.fName.value);
}));

el.fSerialText.addEventListener('change', () => applyQuickFieldChange((bytes) => {
    const offset = findDescriptor(bytes, 0xFF);
    if (offset < 0) {
        throw new Error('EDID 中没有 0xFF 序列号描述符');
    }
    encodeDescriptorText(bytes, offset, el.fSerialText.value);
}));

el.fCaps.addEventListener('input', updateCapsUi);
el.btnCapsDefault.addEventListener('click', () => {
    el.fCaps.value = DEFAULT_CAPS;
    updateCapsUi();
    showToast('能力字符串已恢复为默认值', 'ok');
});

el.fBksv.addEventListener('input', updateBksvBalance);

el.btnAddVcp.addEventListener('click', () => {
    try {
        const entries = collectVcpTable();
        if (entries.length >= VCP_MAX) {
            throw new Error(`VCP 条目不能超过 ${VCP_MAX} 个`);
        }
        const used = new Set(entries.map((entry) => entry.code));
        let code = 0;
        while (code < 256 && (code === 0x10 || code === 0x12 || used.has(code))) {
            code++;
        }
        if (code >= 256) {
            throw new Error('没有可用的 VCP 代码');
        }
        entries.push({ code, type: 1, current: 50, maximum: 100 });
        renderVcpTable(entries);
        showToast(`已添加 VCP 0x${code.toString(16).padStart(2, '0').toUpperCase()}，请按目标显示器修改数值`, 'ok');
    } catch (error) {
        showToast(error.message, 'error');
    }
});

el.btnParseVcp.addEventListener('click', () => {
    try {
        const codes = extractVcpCodesFromCapabilities(el.fCaps.value);
        if (codes.length === 0) {
            throw new Error('能力字符串中没有找到 vcp(...) 列表');
        }
        if (!window.confirm('将根据能力字符串重建 VCP 表（亮度 0x10 和对比度 0x12 保持不变），继续吗？')) {
            return;
        }
        const entries = buildVcpEntriesFromCapabilities(el.fCaps.value, []);
        renderVcpTable(entries);
        showToast(`已从能力字符串生成 ${entries.length} 个 VCP 条目，请核对类型和数值`, 'ok');
    } catch (error) {
        showToast(error.message, 'error');
    }
});

el.vcpTableBody.addEventListener('click', (event) => {
    const target = event.target;
    if (!(target instanceof HTMLElement) || target.dataset.action !== 'remove') {
        return;
    }
    try {
        const entries = collectVcpTable();
        const row = target.closest('tr[data-row]');
        if (!row) {
            return;
        }
        const index = Number(row.dataset.row);
        entries.splice(index, 1);
        renderVcpTable(entries);
    } catch (error) {
        showToast(error.message, 'error');
    }
});

const defaultConfig = makeDefaultConfig();
applyConfigToForm(defaultConfig, '内置默认', 'muted');
setConnectedUi(false);
appendLog('DDC Studio 已加载。请连接串口。');
