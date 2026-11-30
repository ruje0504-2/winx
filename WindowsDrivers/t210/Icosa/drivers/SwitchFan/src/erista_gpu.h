/* SPDX-License-Identifier: GPL-2.0-only */
/* Icosa DT + max8973-regulator.c, Switchroot kernel 2d0059fd3167.
 * Caller serializes requests with the SwitchFan lock; SPB owns I2C5. Snapshot before writes;
 * retain the snapshot through partial restore and repeated release. */
#define ERISTA_GPU_PMIC 0x1cu
#define ERISTA_SYSTEM_PMIC 0x3cu
#define ERISTA_GPIO6 0x3cu
#define ERISTA_GPIO_ALT 0x40u
#define ERISTA_ENABLE 0x80u
#define RAIL_ABI 0x00010001u
#define RAIL_QUERY_MAGIC 0x5241494cu
#define RAIL_ACK 0x80000000u
#define RAIL_CLAIMED 1u
#define RAIL_HANDOFF 2u
#define RAIL_ISOLATED 4u
#define RAIL_RELEASE 0x10du
#define RAIL_CLAIM 0x10eu
#define RAIL_HANDOFF_MASK 0xffffff00u
#define RAIL_HANDOFF_MAGIC 0x52484f00u

static struct {
    BOOLEAN owned, changed, prepared, handoff;
    ULONG token, sequence;
    UCHAR saved[6]; /* VOUT, VOUT_DVS, CONTROL1/2, GPIO6, alternate-function bit */
} g_erista;

static BOOLEAN BridgeReadWord(ULONGLONG physical, ULONG *value)
{
    PHYSICAL_ADDRESS address;
    volatile ULONG *reg;
    address.QuadPart = physical;
    reg = MmMapIoSpace(address, sizeof(*reg), MmNonCached);
    if (!reg) return FALSE;
    *value = *reg;
    MmUnmapIoSpace((PVOID)reg, sizeof(*reg));
    return *value != MAXULONG;
}

static BOOLEAN EristaIsolated(VOID)
{
    ULONG reset, clamp;
    return BridgeReadWord(0x6000628cULL, &reset) &&
           BridgeReadWord(0x7000e6d4ULL, &clamp) &&
           (reset & 0x01000000u) && (clamp & 1u);
}

static BOOLEAN EristaWrite(UCHAR address, UCHAR reg, UCHAR value)
{
    UCHAR check;
    return PmicWriteRetry(address, reg, value) &&
           PmicReadRetry(address, reg, &check) && check == value;
}

static VOID EristaDisableDelay(VOID)
{
    LARGE_INTEGER delay;
    delay.QuadPart = -600000; /* Icosa regulator-disable-ramp-delay, 60000 us. */
    KeDelayExecutionThread(KernelMode, FALSE, &delay);
}

static NTSTATUS EristaPrepare(VOID)
{
    UCHAR alternate, enable;
    if (!g_erista.owned || !EristaIsolated()) return STATUS_INVALID_DEVICE_STATE;
    if (g_erista.prepared) return STATUS_SUCCESS;
    g_erista.changed = TRUE;
    if (!PmicReadRetry(ERISTA_GPU_PMIC, 0, &enable) ||
        !EristaWrite(ERISTA_GPU_PMIC, 0, enable & ~ERISTA_ENABLE))
        return STATUS_IO_DEVICE_ERROR;
    EristaDisableDelay();
    /* DT: 12 mV/us, remote sense, falling slew, active discharge, 120 C.
     * max8973_parse_dt defaults ETR off and nominal inductance. */
    if (!EristaWrite(ERISTA_GPU_PMIC, 2, 0x90) ||
        !EristaWrite(ERISTA_GPU_PMIC, 3, 0xad) ||
        !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &alternate) ||
        !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, alternate & ~0x40u) ||
        !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, 0x09))
        return STATUS_IO_DEVICE_ERROR;
    g_erista.prepared = TRUE;
    return STATUS_SUCCESS;
}

static NTSTATUS EristaRestore(VOID)
{
    UCHAR enable, alternate;
    if (!g_erista.owned) return STATUS_SUCCESS;
    if (!EristaIsolated()) return STATUS_DEVICE_BUSY;
    if (g_erista.changed) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, 0, &enable) ||
            !EristaWrite(ERISTA_GPU_PMIC, 0, enable & ~ERISTA_ENABLE))
            return STATUS_IO_DEVICE_ERROR;
        EristaDisableDelay();
        if (!EristaWrite(ERISTA_GPU_PMIC, 2, g_erista.saved[2]) ||
            !EristaWrite(ERISTA_GPU_PMIC, 3, g_erista.saved[3]) ||
            !EristaWrite(ERISTA_GPU_PMIC, 1, g_erista.saved[1]) ||
            !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, g_erista.saved[4]) ||
            !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &alternate) ||
            !EristaWrite(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT,
                (alternate & ~0x40u) | (g_erista.saved[5] & 0x40u)) ||
            !EristaWrite(ERISTA_GPU_PMIC, 0, g_erista.saved[0]))
            return STATUS_IO_DEVICE_ERROR;
    }
    g_erista.owned = g_erista.changed = g_erista.prepared = g_erista.handoff = FALSE;
    return STATUS_SUCCESS;
}

static NTSTATUS EristaRailRequest(BRIDGE_REQUEST *r)
{
    if (r->reg == BRIDGE_QUERY_ADDRESS && !r->write &&
        (r->address == 0 || r->address == RAIL_QUERY_MAGIC)) {
        r->value = ERISTA_GPU_PMIC;
        if (r->address == RAIL_QUERY_MAGIC) {
            r->address = RAIL_ACK | (g_erista.owned ? RAIL_CLAIMED : 0) |
                (g_erista.handoff ? RAIL_HANDOFF : 0) |
                (EristaIsolated() ? RAIL_ISOLATED : 0);
            r->write = (g_erista.sequence << 16) | g_erista.token;
        }
        return STATUS_SUCCESS;
    }
    if (r->reg == RAIL_CLAIM && r->write == 1 && r->value == RAIL_ABI &&
        r->address && r->address <= 0xffffu) {
        UCHAR snapshot[6];
        if (g_erista.owned) return STATUS_DEVICE_BUSY;
        if (!EristaIsolated()) return STATUS_DEVICE_BUSY;
        for (ULONG i = 0; i < 4; ++i)
            if (!PmicReadRetry(ERISTA_GPU_PMIC, (UCHAR)i, &snapshot[i]))
                return STATUS_IO_DEVICE_ERROR;
        if (!PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO6, &snapshot[4]) ||
            !PmicReadRetry(ERISTA_SYSTEM_PMIC, ERISTA_GPIO_ALT, &snapshot[5]))
            return STATUS_IO_DEVICE_ERROR;
        for (ULONG i = 0; i < 6; ++i) g_erista.saved[i] = snapshot[i];
        g_erista.sequence = (g_erista.sequence + 1) & 0xffffu;
        if (!g_erista.sequence) g_erista.sequence = 1;
        if (g_erista.sequence < r->address) g_erista.sequence = r->address;
        g_erista.token = g_erista.sequence;
        g_erista.owned = TRUE;
        g_erista.changed = g_erista.prepared = g_erista.handoff = FALSE;
        r->address = RAIL_ACK | g_erista.token;
        return STATUS_SUCCESS;
    }
    if (r->reg == RAIL_RELEASE && r->write == 1 && r->address == ERISTA_GPU_PMIC) {
        if ((r->value >> 16) != g_erista.token) return STATUS_INVALID_DEVICE_STATE;
        return EristaRestore();
    }
    if (r->reg == BRIDGE_REPORT_GPU_STATUS && r->write == 1 &&
        (r->address & RAIL_HANDOFF_MASK) == RAIL_HANDOFF_MAGIC) {
        if ((r->value >> 16) != g_erista.token) return STATUS_INVALID_DEVICE_STATE;
        g_erista.handoff = g_erista.owned && (r->value & RAIL_HANDOFF);
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_PARAMETER;
}

static NTSTATUS EristaRawRequest(BRIDGE_REQUEST *r)
{
    UCHAR value, selected;
    NTSTATUS status;
    if (r->address != ERISTA_GPU_PMIC || r->reg > 5 || r->write > 1 || r->value > 255)
        return STATUS_INVALID_PARAMETER;
    if (!r->write) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, (UCHAR)r->reg, &value))
            return STATUS_IO_DEVICE_ERROR;
        r->value = value;
        return STATUS_SUCCESS;
    }
    if (!g_erista.owned || r->reg > 1) return STATUS_ACCESS_DENIED;
    /* Icosa's DT constrains active VOUT to 618750..1150000 uV. */
    if ((r->value & 0x7fu) < 2 || (r->value & 0x7fu) > 87)
        return STATUS_ACCESS_DENIED;
    if (r->reg == 0 && (r->value & ERISTA_ENABLE)) {
        if (!PmicReadRetry(ERISTA_GPU_PMIC, 1, &selected)) return STATUS_IO_DEVICE_ERROR;
        if ((selected & 0x7fu) < 2 || (selected & 0x7fu) > 87) return STATUS_ACCESS_DENIED;
    }
    status = EristaPrepare();
    if (!NT_SUCCESS(status)) return status;
    return EristaWrite(ERISTA_GPU_PMIC, (UCHAR)r->reg, (UCHAR)r->value) ?
        STATUS_SUCCESS : STATUS_IO_DEVICE_ERROR;
}
