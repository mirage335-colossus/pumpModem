# Runtime Rebalancing in Matrix Modem

Read the [manuscript PDF](matrix-runtime-assignment.pdf). The article is a computer systems case study of runtime CPU/GPU rebalancing in Matrix Modem. It explains how measurements change numerical strategy, pending-work allocation, device participation, tile size, and host activity. Three vector figures show the feedback loops, the specification's candidate pipeline, and the observed GPU FFT and matrix DFT timings.

The pipeline adapts the Matrix FSK specification's diagram. Its Walsh-Hadamard and broad dechirp/transform branches are identified as specification candidates requiring qualification. A separate historical scheduling experiment reports workload-dependent allocation counts and the cost of exploring alternatives. The article identifies that experiment's scope alongside the current native receiver evidence.

## Rebuild the article

Use Python 3.12 or later with ReportLab and the Liberation Serif and Sans fonts. From the repository root, run:

```sh
python3 -B manuscripts/pdf/matrix-runtime-assignment/render_article.py
```

[manuscript.py](manuscript.py) contains the editable article, tables, and references. [figures.py](figures.py) generates the three vector figures. [render_article.py](render_article.py) produces the PDF. The rebuild does not run the modem.

## Evidence

The implementation discussion describes revision `1083d462d9328ae829b2ddc1c645ea807a2a9846`. Historical timings keep the source and workload boundaries identified in the article and its references.

- [Native dispatch and receiver evidence](../../../docs/matrix-modem.md#native-search-strategies-and-dispatch)
- [Specification's candidate computation graph](../../../_appraisal/matrixModem-FSK.md#what-the-cpu-and-gpu-can-take) and [rebalancing requirements](../../../_appraisal/matrixModem-FSK.md#how-work-is-rebalanced)
- [Coarse-scoring design and its literature review](../../../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
- [Archived transform benchmark methods and build identity](../../../_appraisal/algorithms-matrixModem/fsk-lattice/README.md#gpu-run)
- [Solo timing output](../../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/chunks.out) and [concurrent timing output](../../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/contend.out)
- [Historical allocation and scheduling measurements](../../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/schedule.out)

The article uses retained measurements. The transform probe describes synthetic stage throughput, and the receiver replays describe specific hardware allocations and fixed captures. Sustained live service and broad radio-channel qualification remain open.
