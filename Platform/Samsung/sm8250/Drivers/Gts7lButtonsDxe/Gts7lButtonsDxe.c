/** @file
  Gts7lButtonsDxe - physical buttons for Samsung Galaxy Tab S7 (SM-T870,
  gts7lwifi) as an EFI_SIMPLE_TEXT_INPUT(_EX) device.

  Why this exists: the r8q ButtonsDxe BSP binary was dropped from the
  gts7lwifi skeleton (different GPIO/PMIC mapping) and no open-source
  ButtonsDxe/KeypadDxe exists in edk2-msm - every device ships a BSP
  binary that polls through the closed PmicGpio/PmicPON protocols
  (headers not in tree; only their GUIDs are visible in the generic
  sm8250 ButtonsDxe depex). This driver instead polls the PMIC
  registers directly over the SPMI PMIC arbiter, read-only except for
  one-time GPIO3 input configuration.

  Hardware path (evidence, 2026-12-23):
  - Volume up: NOT a TLMM GPIO. PM8150L (SPMI slave 4) GPIO3,
    active-low, input + pull-up. Live FDT /soc/gpio_keys/vol_up
    gpios=<&pm8150l_gpios 3 GPIO_ACTIVE_LOW> code 115, pinctrl
    key_vol_up pins="gpio3"; LOS DTS input_gts7l_common.dtsi same.
    GPIO peripheral base 0xC200 (pinctrl@c000 reg 0xC000+0xC00,
    pin N at +(N-1)*0x100; FDT interrupt entry <4 0xC2 0 0>
    confirms peripheral 0xC2). Level = RT_STS (0x10) bit0,
    1 = released (pull-up), 0 = pressed.
  - Volume down: PM8150 (SPMI slave 0) PON RESIN, code 114.
    Live FDT qcom,power-on@800/qcom,pon_2 pon-type=1 (RESIN);
    LOS kona-sec-pm-common.dtsi pon_2 = RESIN/KEY_VOLUMEDOWN.
  - Power: PM8150 PON KPDPWR, code 116 (pon_1 pon-type=0).
    PON RT_STS = base 0x800 + 0x10; bit0 = KPDPWR, bit1 = RESIN
    (DTS interrupt specifiers <0 8 0>/<0 8 1> for kpdpwr/resin).
  - SPMI arbiter (live FDT /soc/qcom,spmi@c440000, qcom,ee=0):
    core 0x0C440000+0x1100, chnls 0x0C600000+0x2000000,
    obsrvr 0x0E600000+0x100000. All inside the AOSS MMIO window
    (0x0B000000+0x4000000) in PlatformMemoryMapLib, so device
    mapped. Arbiter v2 register algorithm follows Linux
    drivers/spmi/spmi-pmic-arb.c (channel table at core+0x800,
    channel offset 0x8000*chan + 0x1000*ee, EXT_READL opcode 1 /
    EXT_WRITEL opcode 0, cmd=(opc<<27)|((addr&0xFF)<<4)|bc,
    STATUS DONE/FAILURE/DENIED/DROPPED bits 0..3, reads issued
    on obsrvr, writes on chnls).

  Consumer contract (verified in tree):
  - UniXNU menu reads gST->ConIn SimpleTextIn: SCAN_UP/DOWN move,
    CR/LF/space/SCAN_RIGHT/SCAN_SUSPEND confirm, any key stops the
    countdown. Mapping: VOL+ = SCAN_UP, VOL- = SCAN_DOWN,
    Power = CR.
  - PlatformBootManagerLib (RenegadePkg) BeforeConsole adds
    DevicePathFromHandle(handles[1]) of SimpleTextInputEx to ConIn,
    assuming handles[0] is the ConSplitter virtual handle. The
    Depex on gEfiSimpleTextInProtocolGuid (same as BSP ButtonsDxe)
    keeps this driver dispatched after ConSplitter so that
    assumption holds. A vendor device path is installed so the
    handle also counts as a physical input device for the menu's
    CountInputDevices() and ConSplitter aggregation.

  Sharing the arbiter with BSP SPMI/PmicDxe: transactions are
  per-PPID channels; this driver waits for STATUS.DONE before
  issuing (skipping the poll cycle on timeout) and only reads,
  except the one-time GPIO3 MODE_CTL/EN_CTL setup at entry
  (ABL may not have configured the pin as input). Residual race
  with a BSP transaction on the same channel is a small TOCTOU
  window; worst case one side sees a failed status. Polling stops
  at ExitBootServices so the kernel owns SPMI afterwards.

  NOT verified on hardware yet: arbiter version/channel table
  contents, GPIO3 RT_STS polarity, PON RT_STS bits, and whether
  ABL leaves GPIO3 configured. The driver fails soft: if the
  arbiter is not v2 or a channel is missing, that key simply
  never fires and the menu timeout / USB keyboard paths remain.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/SimpleTextIn.h>
#include <Protocol/SimpleTextInEx.h>

//
// SPMI PMIC arbiter (T870 live FDT, see header). EE = 0 (HLOS).
//
#define SPMI_ARB_CORE_BASE     0x0C440000
#define SPMI_ARB_CORE_SIZE     0x1100
#define SPMI_ARB_CHNLS_BASE    0x0C600000
#define SPMI_ARB_OBSRVR_BASE   0x0E600000
#define SPMI_ARB_VERSION_V2_MIN  0x20010000

#define PMIC_ARB_CMD           0x00
#define PMIC_ARB_STATUS        0x08
#define PMIC_ARB_WDATA0        0x10
#define PMIC_ARB_RDATA0        0x18
#define PMIC_ARB_REG_CHNL(N)   (0x800 + 0x4 * (N))

#define PMIC_ARB_STATUS_DONE     (1 << 0)
#define PMIC_ARB_STATUS_FAILURE  (1 << 1)
#define PMIC_ARB_STATUS_DENIED   (1 << 2)
#define PMIC_ARB_STATUS_DROPPED  (1 << 3)
#define PMIC_ARB_STATUS_ERRORS \
  (PMIC_ARB_STATUS_FAILURE | PMIC_ARB_STATUS_DENIED | PMIC_ARB_STATUS_DROPPED)

#define PMIC_ARB_OP_EXT_WRITEL  0
#define PMIC_ARB_OP_EXT_READL   1

//
// PMIC peripherals. PPID = (slave << 8) | (peripheral base >> 8).
//
#define PON_SLAVE              0            // PM8150
#define PON_BASE               0x800
#define PON_RT_STS             (PON_BASE + 0x10)
#define PON_RT_KPDPWR          (1 << 0)     // power key
#define PON_RT_RESIN           (1 << 1)     // volume down
#define PON_PPID               ((PON_SLAVE << 8) | (PON_BASE >> 8))

#define VOL_UP_SLAVE           4            // PM8150L
#define VOL_UP_GPIO_BASE       0xC200       // GPIO3: 0xC000 + (3-1)*0x100
#define GPIO_RT_STS            0x10         // bit0 = pin level
#define GPIO_MODE_CTL          0x40
#define GPIO_MODE_DIR_MASK     (0x7 << 4)   // 0 = digital input
#define GPIO_MODE_FUNC_MASK    (0x7 << 1)   // 0 = normal function
#define GPIO_EN_CTL            0x46
#define GPIO_EN_MASTER         (1 << 7)
#define VOL_UP_PPID            ((VOL_UP_SLAVE << 8) | (VOL_UP_GPIO_BASE >> 8))

#define POLL_PERIOD_MS         50
#define DEBOUNCE_SAMPLES       2            // 100 ms stable
#define REPEAT_DELAY_POLLS     12           // 600 ms before repeat
#define REPEAT_PERIOD_POLLS    4            // 200 ms repeat (volume only)
#define KEY_QUEUE_SIZE         16
#define MAX_KEY_NOTIFIES       8

typedef enum {
  ButtonVolUp,
  ButtonVolDown,
  ButtonPower,
  ButtonMax
} BUTTON_ID;

typedef struct {
  BOOLEAN  Available;      // arbiter channel found
  UINT32   ChanOffset;     // 0x8000 * chan (EE 0)
  BOOLEAN  Pressed;        // debounced state
  BOOLEAN  Candidate;      // last raw sample
  UINTN    StableCount;
  UINTN    HeldPolls;
} BUTTON_STATE;

typedef struct {
  EFI_KEY_NOTIFY_FUNCTION  Function;
  EFI_KEY_DATA             Registered;   // key to match (0 = wildcard)
} KEY_NOTIFY_ENTRY;

typedef struct {
  EFI_SIMPLE_TEXT_INPUT_PROTOCOL     SimpleTextIn;
  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  SimpleTextInEx;
  EFI_HANDLE                         Handle;
  EFI_EVENT                          PollTimer;
  EFI_EVENT                          ExitBootServicesEvent;
  BUTTON_STATE                       Buttons[ButtonMax];
  EFI_INPUT_KEY                      Queue[KEY_QUEUE_SIZE];
  UINTN                              QueueHead;
  UINTN                              QueueTail;
  KEY_NOTIFY_ENTRY                   Notifies[MAX_KEY_NOTIFIES];
} BUTTONS_PRIVATE;

STATIC BUTTONS_PRIVATE  mPrivate;

STATIC CONST EFI_INPUT_KEY  mButtonKeys[ButtonMax] = {
  { SCAN_UP,   CHAR_NULL },              // volume up
  { SCAN_DOWN, CHAR_NULL },              // volume down
  { SCAN_NULL, CHAR_CARRIAGE_RETURN },   // power = enter
};

//
// Vendor device path so ConSplitter / PlatformBm / menu input
// counting treat this as a physical input device.
//
STATIC CONST struct {
  VENDOR_DEVICE_PATH            Vendor;
  EFI_DEVICE_PATH_PROTOCOL      End;
} mDevicePath = {
  {
    {
      HARDWARE_DEVICE_PATH,
      HW_VENDOR_DP,
      { (UINT8)sizeof (VENDOR_DEVICE_PATH), (UINT8)(sizeof (VENDOR_DEVICE_PATH) >> 8) }
    },
    { 0x8f95ff59, 0x2c64, 0x4474, { 0xb5, 0x8c, 0x33, 0xad, 0xbb, 0xc0, 0x9b, 0x2c } }
  },
  {
    END_DEVICE_PATH_TYPE,
    END_ENTIRE_DEVICE_PATH_SUBTYPE,
    { (UINT8)sizeof (EFI_DEVICE_PATH_PROTOCOL), (UINT8)(sizeof (EFI_DEVICE_PATH_PROTOCOL) >> 8) }
  }
};

STATIC
BOOLEAN
SpmiFindChannel (
  IN  UINT16  Ppid,
  OUT UINT32  *ChanOffset
  )
{
  UINTN   Chan;
  UINT32  RegVal;

  for (Chan = 0; PMIC_ARB_REG_CHNL (Chan) < SPMI_ARB_CORE_SIZE; Chan++) {
    RegVal = MmioRead32 (SPMI_ARB_CORE_BASE + PMIC_ARB_REG_CHNL (Chan));
    if ((RegVal != 0) && (((RegVal >> 8) & 0xFFF) == Ppid)) {
      *ChanOffset = 0x8000 * (UINT32)Chan;   // EE 0
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
BOOLEAN
SpmiWaitDone (
  IN UINTN  Base,
  IN UINT32 ChanOffset
  )
{
  UINTN   Timeout;
  UINT32  Status;

  for (Timeout = 0; Timeout < 200; Timeout++) {
    Status = MmioRead32 (Base + ChanOffset + PMIC_ARB_STATUS);
    if ((Status & PMIC_ARB_STATUS_DONE) != 0) {
      return (Status & PMIC_ARB_STATUS_ERRORS) == 0;
    }

    MicroSecondDelay (1);
  }

  return FALSE;
}

//
// Single-byte SPMI read via the observer channel. Returns FALSE
// (key treated as not pressed) on any arbiter error or if a BSP
// transaction on the same channel does not finish promptly.
//
STATIC
BOOLEAN
SpmiRead8 (
  IN  UINT32  ChanOffset,
  IN  UINT16  Addr,
  OUT UINT8   *Value
  )
{
  UINTN  Base = SPMI_ARB_OBSRVR_BASE + ChanOffset;

  if (!SpmiWaitDone (SPMI_ARB_OBSRVR_BASE, ChanOffset)) {
    return FALSE;
  }

  MmioWrite32 (
    Base + PMIC_ARB_CMD,
    (PMIC_ARB_OP_EXT_READL << 27) | ((UINT32)(Addr & 0xFF) << 4)
    );
  if (!SpmiWaitDone (SPMI_ARB_OBSRVR_BASE, ChanOffset)) {
    return FALSE;
  }

  *Value = (UINT8)MmioRead32 (Base + PMIC_ARB_RDATA0);
  return TRUE;
}

STATIC
BOOLEAN
SpmiWrite8 (
  IN UINT32  ChanOffset,
  IN UINT16  Addr,
  IN UINT8   Value
  )
{
  UINTN  Base = SPMI_ARB_CHNLS_BASE + ChanOffset;

  if (!SpmiWaitDone (SPMI_ARB_CHNLS_BASE, ChanOffset)) {
    return FALSE;
  }

  MmioWrite32 (Base + PMIC_ARB_WDATA0, Value);
  MmioWrite32 (
    Base + PMIC_ARB_CMD,
    (PMIC_ARB_OP_EXT_WRITEL << 27) | ((UINT32)(Addr & 0xFF) << 4)
    );
  return SpmiWaitDone (SPMI_ARB_CHNLS_BASE, ChanOffset);
}

STATIC
BOOLEAN
ReadRawPressed (
  IN BUTTON_ID  Id
  )
{
  UINT8  Value;

  switch (Id) {
    case ButtonVolUp:
      if (!mPrivate.Buttons[Id].Available ||
          !SpmiRead8 (mPrivate.Buttons[Id].ChanOffset,
                      VOL_UP_GPIO_BASE + GPIO_RT_STS, &Value))
      {
        return FALSE;
      }
      return (Value & 0x1) == 0;   // active-low, pull-up idle
    case ButtonVolDown:
    case ButtonPower:
      if (!mPrivate.Buttons[Id].Available ||
          !SpmiRead8 (mPrivate.Buttons[Id].ChanOffset, PON_RT_STS, &Value))
      {
        return FALSE;
      }
      return (Value & ((Id == ButtonPower) ? PON_RT_KPDPWR : PON_RT_RESIN)) != 0;
    default:
      return FALSE;
  }
}

STATIC
VOID
QueueKey (
  IN BUTTON_ID  Id
  )
{
  UINTN         Next;
  UINTN         Index;
  EFI_KEY_DATA  KeyData;

  Next = (mPrivate.QueueTail + 1) % KEY_QUEUE_SIZE;
  if (Next != mPrivate.QueueHead) {
    mPrivate.Queue[mPrivate.QueueTail] = mButtonKeys[Id];
    mPrivate.QueueTail = Next;
  }

  gBS->SignalEvent (mPrivate.SimpleTextIn.WaitForKey);
  gBS->SignalEvent (mPrivate.SimpleTextInEx.WaitForKeyEx);

  ZeroMem (&KeyData, sizeof (KeyData));
  KeyData.Key = mButtonKeys[Id];
  for (Index = 0; Index < MAX_KEY_NOTIFIES; Index++) {
    EFI_KEY_DATA  *Reg = &mPrivate.Notifies[Index].Registered;
    if ((mPrivate.Notifies[Index].Function != NULL) &&
        ((Reg->Key.ScanCode == SCAN_NULL) ||
         (Reg->Key.ScanCode == KeyData.Key.ScanCode)) &&
        ((Reg->Key.UnicodeChar == CHAR_NULL) ||
         (Reg->Key.UnicodeChar == KeyData.Key.UnicodeChar)))
    {
      // This edk2 vintage: EFI_KEY_NOTIFY_FUNCTION takes KeyData only.
      mPrivate.Notifies[Index].Function (&KeyData);
    }
  }
}

STATIC
VOID
EFIAPI
PollButtons (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  BUTTON_ID     Id;
  BUTTON_STATE  *Button;
  BOOLEAN       Raw;

  for (Id = ButtonVolUp; Id < ButtonMax; Id++) {
    Button = &mPrivate.Buttons[Id];
    if (!Button->Available) {
      continue;
    }

    Raw = ReadRawPressed (Id);
    if (Raw == Button->Candidate) {
      if (Button->StableCount < DEBOUNCE_SAMPLES) {
        Button->StableCount++;
      }
    } else {
      Button->Candidate   = Raw;
      Button->StableCount = 1;
    }

    if ((Button->StableCount >= DEBOUNCE_SAMPLES) &&
        (Button->Pressed != Button->Candidate))
    {
      Button->Pressed   = Button->Candidate;
      Button->HeldPolls = 0;
      if (Button->Pressed) {
        QueueKey (Id);
      }
    } else if (Button->Pressed && (Id != ButtonPower)) {
      Button->HeldPolls++;
      if ((Button->HeldPolls >= REPEAT_DELAY_POLLS) &&
          (((Button->HeldPolls - REPEAT_DELAY_POLLS) % REPEAT_PERIOD_POLLS) == 0))
      {
        QueueKey (Id);
      }
    }
  }
}

STATIC
VOID
EFIAPI
OnExitBootServices (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  if (mPrivate.PollTimer != NULL) {
    gBS->SetTimer (mPrivate.PollTimer, TimerCancel, 0);
    gBS->CloseEvent (mPrivate.PollTimer);
    mPrivate.PollTimer = NULL;
  }
}

STATIC
EFI_STATUS
EFIAPI
ButtonsReset (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  IN BOOLEAN                         ExtendedVerification
  )
{
  EFI_TPL  OldTpl = gBS->RaiseTPL (TPL_CALLBACK);

  mPrivate.QueueHead = 0;
  mPrivate.QueueTail = 0;
  gBS->RestoreTPL (OldTpl);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ButtonsReadKeyStroke (
  IN  EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  OUT EFI_INPUT_KEY                   *Key
  )
{
  EFI_TPL  OldTpl;

  if (Key == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  OldTpl = gBS->RaiseTPL (TPL_CALLBACK);
  if (mPrivate.QueueHead == mPrivate.QueueTail) {
    gBS->RestoreTPL (OldTpl);
    return EFI_NOT_READY;
  }

  *Key = mPrivate.Queue[mPrivate.QueueHead];
  mPrivate.QueueHead = (mPrivate.QueueHead + 1) % KEY_QUEUE_SIZE;
  gBS->RestoreTPL (OldTpl);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ButtonsResetEx (
  IN EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN BOOLEAN                            ExtendedVerification
  )
{
  return ButtonsReset (&mPrivate.SimpleTextIn, ExtendedVerification);
}

STATIC
EFI_STATUS
EFIAPI
ButtonsReadKeyStrokeEx (
  IN  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  OUT EFI_KEY_DATA                       *KeyData
  )
{
  EFI_STATUS  Status;

  if (KeyData == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (KeyData, sizeof (*KeyData));
  Status = ButtonsReadKeyStroke (&mPrivate.SimpleTextIn, &KeyData->Key);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
ButtonsSetState (
  IN EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN EFI_KEY_TOGGLE_STATE               *KeyToggleState
  )
{
  return EFI_SUCCESS;   // no toggle state on physical buttons
}

STATIC
EFI_STATUS
EFIAPI
ButtonsRegisterKeyNotify (
  IN  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN  EFI_KEY_DATA                       *KeyData,
  IN  EFI_KEY_NOTIFY_FUNCTION            KeyNotificationFunction,
  OUT VOID                               **NotifyHandle
  )
{
  UINTN  Index;

  if ((KeyNotificationFunction == NULL) || (NotifyHandle == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  for (Index = 0; Index < MAX_KEY_NOTIFIES; Index++) {
    if (mPrivate.Notifies[Index].Function == NULL) {
      mPrivate.Notifies[Index].Function = KeyNotificationFunction;
      if (KeyData != NULL) {
        CopyMem (&mPrivate.Notifies[Index].Registered, KeyData, sizeof (EFI_KEY_DATA));
      } else {
        ZeroMem (&mPrivate.Notifies[Index].Registered, sizeof (EFI_KEY_DATA));
      }
      *NotifyHandle = &mPrivate.Notifies[Index];
      return EFI_SUCCESS;
    }
  }

  return EFI_OUT_OF_RESOURCES;
}

STATIC
EFI_STATUS
EFIAPI
ButtonsUnregisterKeyNotify (
  IN EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN VOID                               *NotificationHandle
  )
{
  UINTN  Index;

  for (Index = 0; Index < MAX_KEY_NOTIFIES; Index++) {
    if (NotificationHandle == &mPrivate.Notifies[Index]) {
      mPrivate.Notifies[Index].Function = NULL;
      ZeroMem (&mPrivate.Notifies[Index].Registered, sizeof (EFI_KEY_DATA));
      return EFI_SUCCESS;
    }
  }

  return EFI_INVALID_PARAMETER;
}

//
// One-time GPIO3 setup: digital input, normal function, master
// enable. Pull-up / VIN source left as ABL left them (DTS default
// is pull-up, power-source 0). Read-modify-write, verified by
// readback of RT_STS in the caller.
//
STATIC
VOID
ConfigureVolUpGpio (
  VOID
  )
{
  UINT32  ChanOffset = mPrivate.Buttons[ButtonVolUp].ChanOffset;
  UINT8   Value;

  if (SpmiRead8 (ChanOffset, VOL_UP_GPIO_BASE + GPIO_MODE_CTL, &Value)) {
    UINT8  NewValue = Value & ~(GPIO_MODE_DIR_MASK | GPIO_MODE_FUNC_MASK);
    if (NewValue != Value) {
      SpmiWrite8 (ChanOffset, VOL_UP_GPIO_BASE + GPIO_MODE_CTL, NewValue);
    }
  }

  if (SpmiRead8 (ChanOffset, VOL_UP_GPIO_BASE + GPIO_EN_CTL, &Value) &&
      ((Value & GPIO_EN_MASTER) == 0))
  {
    SpmiWrite8 (ChanOffset, VOL_UP_GPIO_BASE + GPIO_EN_CTL, Value | GPIO_EN_MASTER);
  }
}

EFI_STATUS
EFIAPI
Gts7lButtonsDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  UINT32      Version;
  UINT32      PonOffset;
  UINT32      GpioOffset;
  BUTTON_ID   Id;

  ZeroMem (&mPrivate, sizeof (mPrivate));

  Version = MmioRead32 (SPMI_ARB_CORE_BASE);
  if (Version >= SPMI_ARB_VERSION_V2_MIN) {
    if (SpmiFindChannel (PON_PPID, &PonOffset)) {
      mPrivate.Buttons[ButtonVolDown].Available  = TRUE;
      mPrivate.Buttons[ButtonVolDown].ChanOffset = PonOffset;
      mPrivate.Buttons[ButtonPower].Available    = TRUE;
      mPrivate.Buttons[ButtonPower].ChanOffset   = PonOffset;
    }

    if (SpmiFindChannel (VOL_UP_PPID, &GpioOffset)) {
      mPrivate.Buttons[ButtonVolUp].Available  = TRUE;
      mPrivate.Buttons[ButtonVolUp].ChanOffset = GpioOffset;
      ConfigureVolUpGpio ();
    }
  }

  DEBUG ((
    DEBUG_INFO,
    "Gts7lButtonsDxe: arbiter version 0x%x, vol+ %a, pon %a\n",
    Version,
    mPrivate.Buttons[ButtonVolUp].Available ? "ok" : "missing",
    mPrivate.Buttons[ButtonPower].Available ? "ok" : "missing"
    ));

  //
  // Seed debounced state from hardware so a button held during
  // boot (e.g. VOL- combo) does not fire a phantom key that would
  // stop the menu countdown; only a fresh press after release
  // counts.
  //
  for (Id = ButtonVolUp; Id < ButtonMax; Id++) {
    mPrivate.Buttons[Id].Pressed     = ReadRawPressed (Id);
    mPrivate.Buttons[Id].Candidate   = mPrivate.Buttons[Id].Pressed;
    mPrivate.Buttons[Id].StableCount = DEBOUNCE_SAMPLES;
  }

  mPrivate.SimpleTextIn.Reset         = ButtonsReset;
  mPrivate.SimpleTextIn.ReadKeyStroke = ButtonsReadKeyStroke;
  Status = gBS->CreateEvent (
                  EVT_NOTIFY_WAIT, TPL_CALLBACK, NULL, NULL,
                  &mPrivate.SimpleTextIn.WaitForKey
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  mPrivate.SimpleTextInEx.Reset               = ButtonsResetEx;
  mPrivate.SimpleTextInEx.ReadKeyStrokeEx     = ButtonsReadKeyStrokeEx;
  mPrivate.SimpleTextInEx.SetState            = ButtonsSetState;
  mPrivate.SimpleTextInEx.RegisterKeyNotify   = ButtonsRegisterKeyNotify;
  mPrivate.SimpleTextInEx.UnregisterKeyNotify = ButtonsUnregisterKeyNotify;
  Status = gBS->CreateEvent (
                  EVT_NOTIFY_WAIT, TPL_CALLBACK, NULL, NULL,
                  &mPrivate.SimpleTextInEx.WaitForKeyEx
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &mPrivate.Handle,
                  &gEfiDevicePathProtocolGuid, &mDevicePath,
                  &gEfiSimpleTextInProtocolGuid, &mPrivate.SimpleTextIn,
                  &gEfiSimpleTextInputExProtocolGuid, &mPrivate.SimpleTextInEx,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = gBS->CreateEvent (
                  EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                  PollButtons, NULL, &mPrivate.PollTimer
                  );
  if (!EFI_ERROR (Status)) {
    gBS->SetTimer (
           mPrivate.PollTimer, TimerPeriodic,
           EFI_TIMER_PERIOD_MILLISECONDS (POLL_PERIOD_MS)
           );
  }

  gBS->CreateEventEx (
         EVT_NOTIFY_SIGNAL, TPL_CALLBACK, OnExitBootServices, NULL,
         &gEfiEventExitBootServicesGuid, &mPrivate.ExitBootServicesEvent
         );

  return EFI_SUCCESS;
}
