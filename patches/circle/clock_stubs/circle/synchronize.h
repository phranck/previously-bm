//
// synchronize.h
//
// Host-safe synchronization declarations for Circle's clock tests.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_SYNCHRONIZE_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_SYNCHRONIZE_H_

#define DATA_CACHE_LINE_LENGTH_MAX 64
#define DMA_BUFFER(type, name, num) alignas(DATA_CACHE_LINE_LENGTH_MAX) type name[num]
#define TASK_LEVEL 0
#define IRQ_LEVEL 1
#define PeripheralEntry() ((void)0)
#define PeripheralExit() ((void)0)
#define DataSyncBarrier() ((void)0)
#define DataMemBarrier() ((void)0)
#define InstructionSyncBarrier() ((void)0)

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_SYNCHRONIZE_H_
