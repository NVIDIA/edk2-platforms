/** @file
  IPMI Os watchdog timer Driver.

  Copyright (c) 2018 - 2019, Intel Corporation. All rights reserved.<BR>
  Copyright (C) 2026 Advanced Micro Devices, Inc. All rights reserved.<BR>
  Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/IpmiCommandLib.h>
#include <Library/PcdLib.h>
#include <IndustryStandard/Ipmi.h>

#define MAX_OS_WDT_TIMEOUT_VALUE  (MAX_UINT16 / 10)
BOOLEAN  OsWdtEventHandled = FALSE;

EFI_EVENT  mExitBootServicesEvent;

/**

Routine Description:
  Enable the OS Boot Watchdog Timer.
  Is called only on legacy or EFI OS boot.

Arguments:
  @param [in] Event    - Event type
  @param [in] Context - Context for the event

Returns:
  None

**/
VOID
EFIAPI
EnableEfiOsBootWdtHandler (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_STATUS                       Status;
  IPMI_SET_WATCHDOG_TIMER_REQUEST  SetWatchdogTimer;
  UINT8                            CompletionCode;
  UINT32                           OsWdtTimeoutValue = PcdGet32 (PcdOsWdtTimeoutValue);
  UINT16                           OsWdtTimeoutValue100ms;

  if (OsWdtTimeoutValue == 0) {
    DEBUG ((DEBUG_ERROR, "OS Watchdog Timer is disabled\n"));
    return;
  }

  DEBUG ((DEBUG_ERROR, "%a: OS Watchdog Timer timeout value: %u seconds\n", __FUNCTION__, OsWdtTimeoutValue));

  //
  // Make sure it processes once only.
  //
  if (OsWdtEventHandled) {
    return;
  }

  OsWdtEventHandled = TRUE;

  //
  // Per IPMI specification, the timeout value is in units of 100ms.
  //
  if (OsWdtTimeoutValue > MAX_OS_WDT_TIMEOUT_VALUE) {
    DEBUG ((DEBUG_ERROR, "%a: Timeout value %u seconds exceeds maximum UINT16 value, clamping to %u seconds\n", __FUNCTION__, OsWdtTimeoutValue, (MAX_UINT16 / 10)));
    OsWdtTimeoutValue100ms = MAX_UINT16;
  } else {
    OsWdtTimeoutValue100ms = (UINT16)(OsWdtTimeoutValue * 10);
  }

  ZeroMem (&SetWatchdogTimer, sizeof (SetWatchdogTimer));
  //
  // Just flip the Timer Use bit. This should release the timer.
  //
  SetWatchdogTimer.TimerUse.Bits.TimerRunning    = 1;
  SetWatchdogTimer.TimerUse.Bits.TimerUse        = IPMI_WATCHDOG_TIMER_OS_LOADER;
  SetWatchdogTimer.TimerActions.Uint8            = IPMI_WATCHDOG_TIMER_ACTION_HARD_RESET;
  SetWatchdogTimer.TimerUseExpirationFlagsClear &= ~BIT4;
  SetWatchdogTimer.TimerUseExpirationFlagsClear |= BIT1 | BIT2;
  SetWatchdogTimer.InitialCountdownValue         = OsWdtTimeoutValue100ms; // 100ms / count

  CompletionCode = IPMI_COMP_CODE_UNSPECIFIED;
  Status         = IpmiSetWatchdogTimer (&SetWatchdogTimer, &CompletionCode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set watchdog timer: %r\n", __FUNCTION__, Status));
    return;
  }

  if (CompletionCode != IPMI_COMP_CODE_NORMAL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set watchdog timer (CC: 0x%02X)\n", __FUNCTION__, CompletionCode));
    return;
  }

  //
  // Start the watchdog timer.
  //
  CompletionCode = IPMI_COMP_CODE_UNSPECIFIED;
  Status         = IpmiResetWatchdogTimer (&CompletionCode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to reset watchdog timer: %r\n", __FUNCTION__, Status));
    return;
  }

  if (CompletionCode != IPMI_COMP_CODE_NORMAL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to reset watchdog timer (CC: 0x%02X)\n", __FUNCTION__, CompletionCode));
    return;
  }

  return;
}

/**

Routine Description:
  This is the standard EFI driver point. This function initializes
  the private data required for creating OS Watchdog Timer Driver.

Arguments:
  As required for DXE driver entry routine.
  ImageHandle - ImageHandle of the loaded driver
  SystemTable - Pointer to the System Table

Returns:
  @retval EFI_SUCCESS           Protocol successfully started and installed.
  @retval EFI_OUT_OF_RESOURCES  The event could not be allocated.

**/
EFI_STATUS
EFIAPI
DriverInit (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = gBS->CreateEvent (
                  EVT_SIGNAL_EXIT_BOOT_SERVICES,
                  TPL_NOTIFY,
                  EnableEfiOsBootWdtHandler,
                  NULL,
                  &mExitBootServicesEvent
                  );

  return Status;
}
