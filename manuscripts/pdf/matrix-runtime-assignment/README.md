# Runtime CPU/GPU Assignment in Matrix Modem

Read the [manuscript PDF](matrix-runtime-assignment.pdf). The article is a computer systems case study of measured Fourier projection selection and coarse-scoring assignment in the native Matrix Modem receiver. Its two vector figures show the receiver’s feedback paths and the observed GPU FFT vs. selected-bin matrix DFT timings.

## Rebuild the article

Use Python 3.12 or later with ReportLab and the Liberation Serif and Sans fonts. From the repository root, run:

```sh
python3 -B manuscripts/pdf/matrix-runtime-assignment/render_article.py
```

[manuscript.py](manuscript.py) contains the editable article, tables, and references. [figures.py](figures.py) generates both vector figures. [render_article.py](render_article.py) produces the PDF. The rebuild does not run the modem.

## Evidence

The implementation discussion describes revision `f976cd6c5e36031c9dfd6f4a1683eaa00e95f7ea`. Historical timings keep the source and workload boundaries identified in the article and its references.

- [Native dispatch and receiver evidence](../../../docs/matrix-modem.md#native-search-strategies-and-dispatch)
- [Coarse-scoring design and its literature review](../../../_ref/algorithms-matrixModem/fsk-gpu-routing.md#claimed-rounds-instead-of-planned-splits)
- [Archived transform benchmark methods and build identity](../../../_appraisal/algorithms-matrixModem/fsk-lattice/README.md#gpu-run)
- [Solo timing output](../../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/chunks.out) and [concurrent timing output](../../../_appraisal/algorithms-matrixModem/fsk-lattice/results/gpu/contend.out)

The article uses retained measurements. The transform probe describes synthetic stage throughput, and the receiver replays describe specific hardware allocations and fixed captures. Sustained live service and broad radio-channel qualification remain open.
