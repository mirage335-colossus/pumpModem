# Prompt-alignment reassessment

The manuscript was reassessed after the author clarified that appropriate restraint was central to the original request. The earlier article at Git revision `68320aa4a8350888b44364e9cb48b594bca6b14c` described editorial differences and specification-supported additions without adequately evaluating whether those additions were warranted. The underlying five outputs and mechanical measurements are preserved. This note records the corrected evaluation and its provenance.

## Evaluation authority

The original request explicitly asked to preserve the human-readable style and minimize editing. The later author clarification explained that correcting adequate original wording was unhelpful. It identified the replacement of the control label `Shift` with `Nominal shift` as unnecessary and the changes to `FSK spacing` and `FSK tone rate` as appropriate ambiguity resolution. That later clarification informs the present evaluation and was unavailable to the generating agents.

The author tentatively preferred Astra-6, followed by Terra-6.1 and Sol-6.1, with Astra-6.2 and Sol-6.2 weakest, and explicitly invited a more detailed evaluation that could change that view. This ordering was treated as a hypothesis, with the prompt and the clarified examples supplying the evaluation criteria.

For each changed passage, the analysis asks what defect existed, whether the reference supports the replacement, whether the request warrants it, what a smaller adequate repair would be, and whether adequate meaning or authorial voice was displaced. Technically correct content can still be an inappropriate edit. Missing optional specification detail is not treated as a failure.

## Complete passage audit

`alignment-audit.csv` covers all 36 revised physical lines across the five outputs. Each row retains the baseline line number, exact original and revised text, a classification, and the analyst's reason. Mixed classifications are permitted because a sentence may correct a term and also add unnecessary detail.

| Code | Interpretation |
| --- | --- |
| R | Repairs a concrete ambiguity in the quantity labels or units identified by the task. |
| L | Local explanation or terminology clarification relevant to the requested subject, with optional extent. |
| A | Addresses the possible confusion between secret keys and keystream addresses. This is a legitimate additional correction, with scope relevance open to interpretation. |
| X | Accurate or reference-compatible substitution or expansion with insufficient demonstrated need under the minimal-edit request. |
| M | Alters, generalizes, or displaces adequate authorial guidance or specificity. This classification does not itself imply a technical falsehood. |

The codes are interpretive annotations. They are not additive scores, calibrated severities, or counts of independent failures. The audit distinguishes an adequate control label from an addressing explanation where the word `nominal` can help. It also distinguishes a supported phase rule from a necessary correction. The original phrase `without unnecessary phase or amplitude shifts` already allows necessary keyed modulation.

L records optional explanation close to the targeted terminology, such as defining spacing or converting the corrected example to tone duration. It does not mark the whole change as necessary or approve every clause. X identifies avoidable substitution, redundancy, or scope expansion beyond that local explanation. The prose assessment supplies the rationale and can qualify either code. Final review distinguished the optional timing/profile additions at line 113 in Astra-6, Astra-6.2 and Sol-6.2 by marking those rows R+L. The more restrained Sol-6.1 and Terra-6.1 corrections at that line remain R.

## Additional reviews

Two fresh AI reviewer contexts received only seven temporary documents containing the baseline brief, pinned specification, and five revised briefs labeled P through T. They received the original request and the later scope examples, including the author's control-label preference. The model identities, manuscript, earlier reviews, and author's tentative ordering were withheld. Both reviewers were instructed to read only those documents and return passage-level judgments. The coordinator knew the mapping and authored the final synthesis.

The mapping was P = Sol-6.1, Q = Astra-6.2, R = Terra-6.1, S = Astra-6, and T = Sol-6.2. The copied revisions were verified against the retained SHA-256 values before review. These were independent fresh contexts using the inherited reviewer configuration, with a shared environment and no statistical independence established.

Reviewer A proposed `S > {P, R} > Q > T`. Reviewer B proposed `S ≈ R > P > Q > T`, while slightly preferring S's preservation. Both identified the key/address correction as legitimate and the original phase wording as compatible with necessary keyed changes. Their main disagreement concerned the relative cost of Terra-6.1's generalized channel examples and Sol-6.1's added detail. Reviewer A accidentally referred once to the renamed control as line 172. The retained data and final audit correctly locate it at line 173.

These reviews reduce direct anchoring on model names and the author's proposed order. They do not establish human preference, inter-rater reliability, or a validated ranking. The final assessment is an evidence-linked qualitative judgment that readers can challenge using the exact passages.

## Synthesis and sensitivity

Astra-6 gives the strongest overall fit when correcting the real ambiguity and preserving concrete original guidance are both valued. It still contains dispensable explanations and a minor link-label change. Terra-6.1 and Sol-6.1 form a contested middle pair. Terra changes less but weakens concrete channel examples. Sol preserves those examples while adding scheduling and interior-cell detail. Astra-6.2 and Sol-6.2 extend more substantially beyond the request, with Sol-6.2 least appropriate under the author's stated priorities.

The top and middle ordering is sensitive to the customer's relative valuation of semantic preservation and optional explanation. Terra can tie Astra if its generalization is regarded as harmless. A broad interpretation requiring the key/address correction improves Astra-6.2's standing on an important dimension. Each output contains changes judged dispensable under the clarified request, and no numeric quality score is inferred from the edit counts.

All five preserve the brief's tentative `auto` option wording. The earlier article highlighted this as a residual issue. Under the clarified minimal-edit remit, there is no established need to redesign those controls. Likewise, failure to import the derived spacing index is not a defect in this task.

The paper proposes task-conditioned intervention costs as a hypothesis for future evaluation. No model size, training recipe, reliability distribution, or lab-level motive can be inferred from these five runs. The causal hypotheses and prospective lab evaluation design are separate from this retrospective artifact audit.

## Retained earlier findings and literature

The first article's mechanical findings remain valid. The five edited-line sets are nested in the order Terra-6.1, Astra-6, Sol-6.1, Astra-6.2, Sol-6.2. Their sizes are 5, 6, 7, 8, and 10. All revised locations, exact texts, token changes, and preservation measurements remain in the original patches and measurements. Their interpretation changes because scope expansion and additional explanation can violate the customer's request.

The original technical illustration described the pinned specification's relationships `T = 1/Δf`, `D = C*T`, and `r = Δf/C`, with integer `C ≥ 1` and flat-interval rate `r`. At 6.25 Hz spacing, one cell lasts 160 ms and two-cell tones give 3.125 tones/s. These are specification geometry, not measured communication performance. The source snapshot retains the definitions and literature links. The corrected manuscript's illustrations focus on the editing decision and task-conditioned utility.

The earlier discussion of collaborative editing and multidimensional evaluation drew on the following sources. Their contextual findings are retained here even though the revised main argument uses more directly relevant instruction-alignment and preference-training literature.

- T. Schick, J. Dwivedi-Yu, Z. Jiang, F. Petroni, P. Lewis, G. Izacard, Q. You, C. Nalmpantis, E. Grave, and S. Riedel. 2023. *PEER: A Collaborative Language Model*. ICLR. The paper treats writing as iterative planning, editing, explanation, and repetition with reference passages. It supports considering inspectable edits as research artifacts. Its architecture and benchmark findings do not describe the five routes here. [Proceedings](https://openreview.net/forum?id=KbYevcLjnc), [author preprint](https://arxiv.org/abs/2208.11663)
- A. R. Fabbri, W. Kryściński, B. McCann, C. Xiong, R. Socher, and D. Radev. 2021. *SummEval: Re-evaluating Summarization Evaluation*. Transactions of the Association for Computational Linguistics 9, 391-409. DOI 10.1162/tacl_a_00373. Its separation of coherence, consistency, fluency, and relevance motivates multidimensional judgment. The summarization results do not validate a metric for minimal technical editing. [Article](https://aclanthology.org/2021.tacl-1.24/)
