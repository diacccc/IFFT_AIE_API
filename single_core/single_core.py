#
# This file is licensed under the Apache License v2.0 with LLVM Exceptions.
# See https://llvm.org/LICENSE.txt for license information.
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#
# (c) Copyright 2025-2026 AMD Inc.
import argparse
import numpy as np
import sys
from ml_dtypes import bfloat16

from aie.extras.context import mlir_mod_ctx
from aie.dialects.aie import *
from aie.dialects.aiex import *
import aie.utils.trace as trace_utils
from aie.iron.controlflow import range_
from aie.iron.dtype import str_to_dtype


microkernel_mac_dim_map = {
    "npu": {
        "bf16": (4, 8, 4),
        "i8": (4, 8, 8),
        "i16": (4, 4, 4),
    },
    "npu2": {
        "bf16": {
            # emulate_bf16_mmul_with_bfp16
            True: (8, 8, 8),
            False: (4, 8, 8),
        },
        "i8": (8, 8, 8),
        "i16": (4, 4, 8),
    },
}


def main():
    argparser = argparse.ArgumentParser(
        prog="AIE FFT MLIR Design (Single Core)",
        description="Emits MLIR code for an FFT design of the given size",
    )
    argparser.add_argument("--dev", type=str, choices=["npu", "npu2"], default="npu2")
    argparser.add_argument("-N", type=int, default=256, help="FFT size (must be power of 2)")
    argparser.add_argument("--dtype_in",  type=str,
        choices=["bf16", "f32", "i16"], default="i16")
    argparser.add_argument("--dtype_out", type=str,
        choices=["f32", "i16"], default="i16")
    argparser.add_argument("--trace_size", type=int, default=0)
    args = argparser.parse_args()
    my_fft(
        args.dev,
        args.N,
        args.dtype_in,
        args.dtype_out,
        args.trace_size,
    )


def ceildiv(a, b):
    return (a + b - 1) // b


def my_fft(dev, N, dtype_in_str, dtype_out_str, trace_size):
    # Pure radix-4 FFT: N must be a power of 4.
    # assert N >= 4 and (N & (N - 1)) == 0, f"N={N} must be a power of 2"

    enable_tracing = trace_size > 0
    N = N * 20

    # cint16 FFT: interleaved (real, imag) int16.
    # Input/output: 2*N int16.
    # Twiddles: (N-1) complex = 2*(N-1) int16, rounded up to 2*N for convenience.
    INPUT_sz   = N * 2
    OUTPUT_sz  = N * 2

    with mlir_mod_ctx() as ctx:
        dev_ty = AIEDevice.npu1_1col if dev == "npu" else AIEDevice.npu2

        @device(dev_ty)
        def device_body():
            input_ty   = np.ndarray[(INPUT_sz,),   np.dtype[np.int16]]
            # twiddle_ty = np.ndarray[(TWIDDLE_sz,), np.dtype[np.int16]]
            output_ty  = np.ndarray[(OUTPUT_sz,),  np.dtype[np.int16]]

            fft  = external_func("fft_stockham_f32",
                                 inputs=[input_ty, output_ty])

            shim_tile = tile(0, 0)
            mem_tile  = tile(0, 1)
            compute_tile2 = tile(0, 2)

            inInput   = object_fifo("inInput",   shim_tile, mem_tile,    2, input_ty)
            memInput  = object_fifo("memInput",  mem_tile,  compute_tile2, 2, input_ty)
            object_fifo_link(inInput, memInput)

            memOutput = object_fifo("memOutput", compute_tile2, mem_tile,  2, output_ty)
            outOutput = object_fifo("outOutput", mem_tile,      shim_tile, 2, output_ty)
            object_fifo_link(memOutput, outOutput)

            tiles_to_trace = [compute_tile2]
            if trace_size > 0:
                trace_utils.configure_packet_tracing_flow(tiles_to_trace, shim_tile)

            @core(compute_tile2, "fft_stockham_f32.o", stack_size=0x4000)
            def core_body():
                for _ in range_(0xFFFFFFFF):
                    elem_out     = memOutput.acquire(ObjectFifoPort.Produce, 1)
                    # zero(elem_out)
                    elem_input   = memInput.acquire(ObjectFifoPort.Consume, 1)
                    # elem_twiddle = memTwiddle.acquire(ObjectFifoPort.Consume, 1)

                    fft(elem_input, elem_out)
                    # fft(elem_input, elem_twiddle, elem_out)
                    memInput.release(ObjectFifoPort.Consume, 1)
                    memOutput.release(ObjectFifoPort.Produce, 1)

            @runtime_sequence(
                np.ndarray[(INPUT_sz,),   np.dtype[np.int16]],
                np.ndarray[(OUTPUT_sz,),  np.dtype[np.int16]],
            )
            def sequence(Input, Output):
                if enable_tracing:
                    trace_utils.configure_packet_tracing_aie2(
                        tiles_to_trace=tiles_to_trace,
                        shim=shim_tile,
                        trace_size=trace_size,
                        coretile_events=[
                            trace_utils.events.PortEvent(
                                trace_utils.events.CoreEvent.PORT_RUNNING_0,
                                port_number=1, master=True),
                            trace_utils.events.PortEvent(
                                trace_utils.events.CoreEvent.PORT_RUNNING_1,
                                port_number=2, master=True),
                            trace_utils.events.PortEvent(
                                trace_utils.events.CoreEvent.PORT_RUNNING_2,
                                port_number=1, master=False),
                            trace_utils.events.CoreEvent.INSTR_EVENT_0,
                            trace_utils.events.CoreEvent.INSTR_EVENT_1,
                            trace_utils.events.CoreEvent.MEMORY_STALL,
                            trace_utils.events.CoreEvent.LOCK_STALL,
                            trace_utils.events.CoreEvent.INSTR_VECTOR,
                        ],
                    )
                npu_dma_memcpy_nd(metadata=inInput,   bd_id=1, mem=Input,
                                  sizes=[1,1,1,INPUT_sz],   strides=[0,0,0,1])
                npu_dma_memcpy_nd(metadata=outOutput, bd_id=0, mem=Output,
                                  sizes=[1,1,1,OUTPUT_sz],  strides=[0,0,0,1])
                dma_wait(outOutput)

    print(ctx.module)


if __name__ == "__main__":
    main()
else:
    print("Not meant to be imported")
    sys.exit(1)
