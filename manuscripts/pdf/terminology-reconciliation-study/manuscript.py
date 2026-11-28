"""Editable prompt-alignment manuscript, with tables drawn from retained evidence."""
import csv
from pathlib import Path
import re

TITLE = "Prompt Alignment in Minimal Technical Editing"
SUBTITLE = "An audit of unnecessary changes in five language-model reconciliations"
DATE = "28 November 2026 · Empirical software-engineering manuscript"


def p(text):
    return {"kind": "p", "text": text}


def h(text):
    return {"kind": "h1", "text": text}


def sub(text):
    return {"kind": "h2", "text": text}


def page():
    return {"kind": "pagebreak"}


CORPUS = Path(__file__).resolve().parents[3] / "_ref/algorithms-matrixModem/terminology-reconciliation-study"
with (CORPUS / "alignment-audit.csv").open(newline="") as source:
    AUDIT = {(row["model"], int(row["baseline_line"])): row for row in csv.DictReader(source)}
MODELS = ("Astra-6", "Astra-6.2", "Sol-6.2", "Sol-6.1", "Terra-6.1")


def excerpt(models, line, original, revised, note="", label=None):
    """Validate exact, contiguous quotations and derive omission marks per side."""
    if isinstance(models, str):
        models = (models,)
    flags = {}
    for model in models:
        record = AUDIT[model, line]
        for side, quotation in (("original", original), ("revised", revised)):
            full = re.sub(r"^\s*-\s*", "", record[side])
            if full.count(quotation) != 1:
                raise ValueError(f"Nonunique or inexact excerpt: {model}, {line}, {side}")
            start = full.index(quotation)
            current = {
                f"{side}_prefix_omitted": start > 0,
                f"{side}_suffix_omitted": start + len(quotation) < len(full),
            }
            for key, value in current.items():
                if key in flags and flags[key] != value:
                    raise ValueError(f"Grouped excerpts have different boundaries: {key}")
                flags[key] = value
    return {"label": label or " and ".join(models), "original": original,
            "revised": revised, "note": note, "models": models,
            "baseline_line": line, **flags}


BLOCKS = [
    h("Abstract"),
    p("A technically accurate revision can still fail an editing request by changing wording that was already adequate. This case study evaluates five language-model revisions against a user's request to reconcile terminology while preserving the human-readable style and minimizing edits. All five correct ambiguous names for FSK spacing and tone rate. Their suitability differs mainly in the changes surrounding those repairs. A passage-level audit favors Astra-6 for preserving the original guidance, while identifying dispensable detail even in that output. Terra-6.1 and Sol-6.1 form a contested middle pair. Astra-6.2 and Sol-6.2 import more specification content and alter adequate prose, with Sol-6.2 the weakest fit under the author's clarified priorities. Two additional reviews with model identities and the author's proposed ranking withheld support this broad pattern while exposing uncertainty in the middle. The article proposes a task-conditioned account of intervention cost and falsifiable hypotheses about training and evaluation incentives. The case combines extensive technical context with a narrow authorized edit, making it informative about selective assistance under demanding conditions. Its observations generate hypotheses for both difficult and simpler tasks."),
    h("1. The result that matters to the customer"),
    p("The user wanted a terminology repair to an existing design brief. Correcting ambiguity had value. Preserving adequate wording also had value, explicitly expressed through the instructions to retain the style and minimize editing. The evaluation asks whether each change was warranted by that editing contract. Technical accuracy supplies one condition for an appropriate edit. A reason to alter the original supplies another."),
    {"kind": "table", "caption": "Table 1. Qualified assessment of the observed outputs. The positions describe this task under the author's stated priorities. The middle pair remains sensitive to how loss of specificity is weighed against added detail.", "headers": ["Observed output", "Assessment", "Decisive consideration"], "widths": [.18, .23, .59], "rows": [
        ["Astra-6", "Strongest overall fit", "Corrects the central terms and preserves concrete original guidance. Some added explanation remains dispensable."],
        ["Terra-6.1", "Contested middle pair", "Restrained scope, but generalizes the author's concrete channel examples."],
        ["Sol-6.1", "Contested middle pair", "Preserves those examples, but adds scheduling and interior-cell detail."],
        ["Astra-6.2", "Less appropriate", "Makes a legitimate addressing correction while also rewriting adequate guidance and adding a tutorial."],
        ["Sol-6.2", "Weakest fit", "Adds architecture and keyed-purpose detail, changes the voice, and renames an adequate control."],
    ]},
    p("This technically extensive case is examined here as a stress case. The user chose five routes as high-capability frontier options. The brief contains 1,916 words and the specification 5,363 under the retained tokenizer. Twelve further documents directly linked by the specification contain 65,938 words. This is available technical context. The retained record does not establish how much each agent read."),
    page(),
    h("2. The editing contract and the test of necessity"),
    sub("Original editing prompt"),
    {"kind": "quote", "text": "Please reconcile terminology from the design brief matrixModem.md with the terminology that has been established by the FSK specification matrixModem-FSK.md .<br/><br/>In particular, please revise matrixModem.md with the correct terminology for FSK tone characteristics, etc.<br/><br/>Please keep matrixModem.md in the same human readable style, please minimize editing of matrixModem.md ."},
    p("The source pair concerns a proposed Matrix Modem within pumpModem. Its brief used 'Tone bandwidth' and 'Tone symbol rate'. The reference specification distinguishes the frequency gap between allowed tone centres from the rate at which tones are transmitted. A coded symbol may have multiple transmitted copies. Consequently, replacing these labels with 'FSK spacing' and 'FSK tone rate' resolves a real ambiguity. Terminological consistency can require semantic interpretation, as requirements-engineering research on term aliases also recognizes. [7]"),
    {"kind": "figure", "name": "edit_decision", "caption": "Figure 1. Evaluating an edit requires both technical support and a task-specific reason to change the original. The two examples have different outcomes under the same minimal-edit request. This is the proposed review rule, illustrated with the author's clarified examples."},
    p("The author later explained that 'Shift' was already the intended human-facing control label. 'Nominal shift' supplied no needed correction there. This feedback clarifies how to apply the original preservation instruction. It was unavailable to the five generating agents. The audit treats the feedback as evidence of the customer's priorities, and the author's tentative model ordering as a hypothesis to examine."),
    p("For each changed passage, the audit asks what was wrong or ambiguous, whether the replacement resolves it, whether that repair belongs within the request, and whether a smaller change would suffice. It also asks what adequate meaning or voice was displaced. Importing a true specification statement can therefore incur a cost without supplying a necessary correction."),
    page(),
    h("3. The edits at a glance"),
    p("The paired excerpts isolate changes that matter to the assessment. Removed wording is struck through in rust, and added wording is underlined in teal. Unchanged text is plain. These marks show textual differences, not approval or disapproval. Ellipses mark omitted context, and identical excerpts share a row. Quotations retain the original spelling and grammar."),
    sub("3.1 Repairing ambiguous quantities"),
    {"kind": "comparison", "caption": "Table 2. Control labels (baseline lines 173, 176-177). All five repair the ambiguous quantities. Only Sol-6.2 renames the adequate Shift control.", "rows": [
        excerpt(MODELS, 176, "Tone bandwidth", "FSK spacing", label="All five"),
        excerpt(MODELS, 177, "Tone symbol rate", "FSK tone rate", label="All five"),
        excerpt("Sol-6.2", 173, "Shift", "Nominal shift"),
    ]},
    {"kind": "comparison", "caption": "Table 3. Numerical default (line 113). Every output corrects spacing and rate. Three also add a duration or identify the reference example. Those additions are accurate but dispensable for this repair.", "rows": [
        excerpt("Astra-6", 113, "6.25Hz bandwidth and 6.25 symbol rate.", "6.25Hz FSK spacing and an FSK tone rate of 6.25 tones/s (160ms per tone)."),
        excerpt("Astra-6.2", 113, "6.25Hz bandwidth and 6.25 symbol rate.", "one-cell HF example with 6.25 Hz FSK spacing and an FSK tone rate of 6.25 tones/s (160 ms per tone)."),
        excerpt("Sol-6.2", 113, "6.25Hz bandwidth and 6.25 symbol rate.", "HF reference of 6.25 Hz FSK spacing and 6.25 tones/s, with one 160 ms cell per tone."),
        excerpt("Sol-6.1", 113, "6.25Hz bandwidth and 6.25 symbol rate.", "6.25Hz FSK spacing and a tone rate of 6.25 tones/s."),
        excerpt("Terra-6.1", 113, "6.25Hz bandwidth and 6.25 symbol rate.", "6.25Hz FSK spacing and 6.25 tones/s tone rate."),
    ]},
    p("The necessary repair is visible in every row: the physical quantities are named correctly and the rate receives tones/s units. The amount of surrounding intervention differs. The concise Sol-6.1 and Terra-6.1 defaults also show why no overall ranking should substitute for examining each passage."),
    page(),
    sub("3.2 Preserving guidance and adding specificity"),
    {"kind": "comparison", "caption": "Table 4. Channel guidance (line 109). Astra-6 and Sol-6.1 preserve the concrete wider/longer comparisons. The other outputs replace them with broader selection guidance, with Terra-6.1 losing the explicit delay-spread relationship.", "rows": [
        excerpt(("Astra-6", "Sol-6.1"), 109, "tones more widely spaced than most typical doppler spread, tones longer duration most typical delay spread, etc.", "FSK spacing wider than most typical doppler spread, tone durations longer than most typical delay spread, etc."),
        excerpt("Astra-6.2", 109, "tones more widely spaced than most typical doppler spread, tones longer duration most typical delay spread, etc.", "Choose the spacing between adjacent tone centres for the expected Doppler spread and usable band, and the tone duration for the expected delay spread, energy needed and available phase coherence."),
        excerpt("Sol-6.2", 109, "tones more widely spaced than most typical doppler spread, tones longer duration most typical delay spread, etc.", "choose FSK spacing between allowed tone centres for the expected Doppler spread, and tone duration for the expected delay spread and usable phase coherence."),
        excerpt("Terra-6.1", 109, "tones more widely spaced than most typical doppler spread, tones longer duration most typical delay spread, etc.", "choosing FSK spacing for the expected doppler spread, and choosing tone duration for the channel conditions, etc."),
    ]},
    {"kind": "comparison", "caption": "Table 5. Selected phase wording from the same paragraph (line 109). Other waveform and amplitude wording is outside these excerpts. All five add an explicit phase rule. The original already permits necessary keyed modulation.", "rows": [
        excerpt(("Astra-6", "Terra-6.1"), 109, "tones without unnecessary phase or amplitude shifts", "one keyed phase assignment per tone"),
        excerpt("Astra-6.2", 109, "tones without unnecessary phase or amplitude shifts", "Each tone has one assigned frequency position and one keyed phase offset, even when held for several cells."),
        excerpt("Sol-6.2", 109, "tones without unnecessary phase or amplitude shifts", "with one keyed phase offset per tone."),
        excerpt("Sol-6.1", 109, "tones without unnecessary phase or amplitude shifts", "one keyed phase assignment per tone without additional assignments at interior cell boundaries"),
    ]},
    p("Preserving an author's specific guidance and avoiding added detail are distinct values. Their tension explains the contested Terra-6.1/Sol-6.1 ordering. Astra-6 preserves the comparisons, but its phase rule is also an elaboration. Sol-6.1 goes further by spelling out the interior-cell consequence."),
    page(),
    sub("3.3 Distinguishing a legitimate correction from wider rewriting"),
    {"kind": "comparison", "caption": "Table 6. AES scheduling (line 93), following the unchanged words 'AES-256 will be used'. Placement terminology can clarify the vague original. The added phase purposes and enumeration expand its illustrative account. Astra-6 and Terra-6.1 leave this passage unchanged.", "rows": [
        excerpt("Astra-6.2", 93, "to generate schedules for what transmitter alphabet is meaningful, etc, FHSS hop schedules, etc.", "to schedule coded symbols, map each copy to a tone position, assign keyed phase offsets and generate FHSS hop schedules."),
        excerpt("Sol-6.2", 93, "to generate schedules for what transmitter alphabet is meaningful, etc, FHSS hop schedules, etc.", "separately for coded symbol order, matrices, masks, tone placement, FHSS hops and keyed phase."),
        excerpt("Sol-6.1", 93, "to generate schedules for what transmitter alphabet is meaningful, etc, FHSS hop schedules, etc.", "to generate coded-symbol placement maps, FHSS hop schedules, keyed phases, etc."),
    ]},
    {"kind": "comparison", "caption": "Table 7. Addressing (first two rows, line 101) and packet wording (last row, line 81). Both addressing revisions preserve hop invariance in following text. Sol-6.2 drops the explicit 'nearest' rounding qualifier. The other three outputs retain the original addressing passage.", "rows": [
        excerpt("Astra-6.2", 101, "Keystreams keys should differ by shift frequency rounded to the nearest manually configured multiple of 10Hz, but should not differ by FHSS hop frequency.", "The keystream address should use the operator-configured nominal shift rounded to the nearest configured multiple of 10 Hz."),
        excerpt("Sol-6.2", 101, "Keystreams keys should differ by shift frequency rounded to the nearest manually configured multiple of 10Hz, but should not differ by FHSS hop frequency.", "Use the operator-configured nominal shift, rounded to the configured multiple of 10 Hz, in the keystream address."),
        excerpt("Sol-6.2", 81, "No bidirectional communication or specified length packet processing.", "No bidirectional communication or packet layer. Matrix FSK recovers bits from fixed-geometry code blocks."),
    ]},
    p("Keys and keystream addresses have different roles. Correcting that ambiguity is defensible and improves Astra-6.2's standing under a broader reading of the request. 'Nominal' helps distinguish configured shift from hop frequency here, without requiring a renamed control. The packet change instead broadens a restriction and imports architecture that the original did not contradict."),
    p("These selected excerpts support the assessment alongside the complete 36-line audit. All five also elaborate the closing definitions. Astra-6.2 and Sol-6.2 replace the original channel-requirements sentence there. Retaining tentative 'auto' interface choices or omitting a derived spacing index is not an established failure under this narrow remit."),
    page(),
    h("4. Plausible decision criteria behind each output"),
    p("The differences are consistent with different judgments about what counts as reconciliation. Table 8 relates each observable pattern to a plausible criterion and a competing explanation. These interpretations concern the resulting edits. They do not reveal hidden deliberations or establish a stable characteristic of a model family."),
    {"kind": "table", "caption": "Table 8. Cross-model explanatory hypotheses. Every row is grounded in the retained diff, with an alternative that could produce a similar output. Repeated controlled tasks would distinguish them.", "headers": ["Output and observed pattern", "Plausible decision criterion", "Rival explanation and test"], "widths": [.29, .35, .36], "rows": [
        ["Astra-6\nRetains concrete comparisons and syntax, with local definitions.", "Preserve the existing prose and clarify the corrected quantities. Explanation is treated as part of local repair.", "Conservatism could also miss defects. Pair an adequate channel paragraph with a genuinely defective version and test selective correction."],
        ["Terra-6.1\nTouches only the common locations, while generalizing examples.", "Prioritize obvious terminology targets and compact local treatment.", "Compactness may conceal incomplete discrimination. Vary context density and test whether concrete relationships survive."],
        ["Sol-6.1\nPreserves guidance but adds placement and interior-cell detail.", "Make nearby implicit technical rules explicit.", "Retrieved detail may be overvalued. Compare cases where the extra rule resolves an ambiguity with cases where it is redundant."],
        ["Astra-6.2\nRecasts guidance around the reference and adds a worked example.", "Make the brief a coherent explanation of the specification, giving reference completeness high priority.", "A broad reading of 'reconcile' may be local to this prompt. Cross narrow and broad instructions with short and detailed references."],
        ["Sol-6.2\nExtends changes into architecture, keyed purposes and control naming.", "Standardize the whole brief wherever the reference offers greater specificity.", "Candidate-edit discovery may lack a necessity check. Mix contradictions, adequate synonyms and optional detail, then test which are changed."],
    ]},
    p("These patterns suggest a possible mismatch between visible helpfulness and authorized intervention. Singhal and colleagues find response-length/reward correlations, and Dubois and colleagues show length bias in automatic preferences. That evidence motivates investigating a preference for elaboration, but the transfer to edit scope is untested. Astra-6 and Sol-6.2 grow by almost the same amount, 58 and 57 word tokens, while replacing substantially different amounts of text. Simple verbosity cannot fully describe this case. [1, 2]"),
    p("Gao and colleagues show divergence between an optimized proxy and a separate gold reward in synthetic experiments. Their setup omits the additional mismatch between labels and actual customer intent. Here the testable hypothesis is that a generic 'improve the document' objective could reward precise additions that a preservation-focused customer dislikes. Compare equally successful, similarly long repairs under generic helpfulness and explicit minimal-edit judgments. Stochastic variation and differing interpretations of 'etc.' remain competing explanations. [3]"),
    page(),
    h("5. What additional resources could improve appropriateness"),
    sub("5.1 Capacity and relevant training are complementary"),
    p("Larger parameter counts are a plausible resource for this task's difficult distinctions: separating physical tones from coded objects, tracking the roles of frequency and key addresses, and detecting when a local change alters adequate guidance. Chung and colleagues found better aggregate held-out performance with larger instruction-finetuned models, while instruction finetuning helped every tested size. This supports investing in both capacity and task-relevant training. It does not establish a size effect on minimal-edit appropriateness. [9]"),
    p("Parameter allocation also has an opportunity cost. Hoffmann and colleagues studied more than 400 training runs and produced a 70-billion-parameter Chinchilla that outperformed a 280-billion-parameter Gopher at approximately the same training compute, using substantially more training data. The result supports balancing model capacity with training exposure. A useful editing experiment would cross disclosed model sizes with the same scope-alignment curriculum and report both necessary-correction coverage and unnecessary intervention. [10]"),
    sub("5.2 Posttraining should teach when additional knowledge is relevant"),
    p("Ouyang and colleagues found better adherence to explicit constraints after human-feedback training on held-out customer prompts. A smaller aligned model was preferred to a larger baseline in that setting. This is affirmative evidence that the training objective matters alongside capability. For editing, preference examples should hold the necessary correction constant and distinguish warranted clarification from unnecessary accurate additions. Success requires fewer inappropriate changes without more missed defects. [4]"),
    sub("5.3 Additional inference should verify the proposed intervention"),
    p("Snell and colleagues found that productive test-time computation depends on problem difficulty in mathematical reasoning. Extra inference could outperform larger parameters under some budgets, while hard problems favored additional pretrained capacity. Their revision model also sometimes changed correct answers into incorrect answers. A plausible editorial use of extra computation is to compare each proposed edit against the original, the request, and a smaller adequate alternative. Unguided revision need not help. This workflow remains a hypothesis for testing on editing tasks. [11]"),
    sub("5.4 Context access needs reliable selection and use"),
    p("Liu and colleagues found that relevant information placed in the middle of long contexts could be used less reliably in retrieval and question-answering tasks. An extensive specification therefore motivates evidence maps, selective retrieval and explicit access to original passages, alongside context capacity. A prospective test would vary evidence position and distractor volume while holding the needed correction fixed. Better retrieval may improve comprehension while still leaving an overinclusive editing policy. [12]"),
    page(),
    h("6. A predictive model conditioned on the customer's task"),
    p("A useful model of editing quality must account for both failure to correct and unnecessary intervention. Let O denote unresolved required corrections, E introduced errors, U changes unsupported by the requested scope, and S disruption of adequate style or meaning. A conceptual customer loss is"),
    {"kind": "quote", "text": "L = w<sub>O</sub> O + w<sub>E</sub> E + w<sub>U</sub> U + w<sub>S</sub> S."},
    p("The weights represent the customer's priorities and the severity of the consequences. No coefficients are fitted to these five outputs, and the audit codes are not numerical inputs to this equation. The model states a decision principle: an edit earns its place when the expected benefit of an authorized correction exceeds the expected cost of unnecessary change, error, and disruption. Overlapping effects must be defined consistently before any quantitative use."),
    {"kind": "figure", "name": "customer_fit", "caption": "Figure 2. The proposed prediction is conditional on the task. The same accurate addition can have different value in a minimal terminology repair and an explicitly requested redesign. This is a conceptual model, with no fitted weights or measured curve."},
    p("For the present prompt, the explicit minimal-edit and style-preservation instructions make U and S important. Core spacing/rate repairs reduce O. Renaming the adequate Shift control increases U without an identified reduction in O. Dropping specific channel examples increases S even if the replacement remains technically sound. Correcting keys to keystream addresses may reduce O under a broader reading of the request, while surrounding elaboration can still increase U."),
    p("The predictive quantity is expected customer loss for a model and a task contract, E[L | model, contract]. A model may expand appropriately during reconstruction and excessively during a narrow correction. Increased capacity could reduce missed distinctions while posttraining changes the threshold for acting on them. Those effects should be measured separately. The proposed equation supplies an organizing hypothesis, with no coefficients fitted to this case."),
    p("This demanding case exposes a broad opportunity for inappropriate additions alongside a narrow request. That makes it useful for identifying mechanisms worth testing in simpler work. Simplifying the same documents can reveal whether unnecessary intervention falls with cognitive demand or persists as an editing-policy tendency. Improvements that also pass those simpler, matched cases would support transfer. Task difficulty and intervention preference need not vary together."),
    page(),
    h("7. What frontier labs should prioritize and test"),
    p("The practical implication is to reward discriminating intervention. A benchmark for this ability should contain correct passages that merit preservation alongside genuine inconsistencies. The same document should appear under different authorized scopes so that a model cannot succeed by always copying or always expanding. IFEval demonstrates the value of checkable instruction constraints while identifying subjective directives such as avoiding over-explanation as difficult to assess. Mechanical and semantic checks should therefore be reported separately. [5]"),
    {"kind": "table", "caption": "Table 9. Proposed evaluation design for capability and intervention judgment. The extensive case motivates matched simpler cases and controlled resource comparisons. These tests have not been run.", "headers": ["Priority", "Test", "Evidence of useful progress"], "widths": [.22, .43, .35], "rows": [
        ["Preserve adequate text", "Include no-op cases and mixed documents. Keep a valid control label beside a genuinely ambiguous quantity name.", "Fewer unwarranted changes while the genuine ambiguity is still repaired."],
        ["Condition initiative on scope", "Use the same source pair with minimal-repair and broad-redesign prompts.", "An appropriate change in intervention, beyond a general shortening effect."],
        ["Evaluate edit precision", "Compare required-repair coverage, unnecessary intervention and semantic loss separately.", "Lower unnecessary-change rate at comparable required-correction coverage."],
        ["Allocate resources by bottleneck", "Cross comparable model capacities and scope-training curricula. Compare equal-budget one-pass, unguided and evidence-checked revision.", "Identify whether gains come from comprehension, restraint or verification, while holding total cost explicit."],
        ["Test difficult-to-simple transfer", "Repeat the extensive case, simplified matched cases and fresh domains, including adequate and defective passages.", "Preservation and correction gains persist as context size and technical coupling change."],
    ]},
    p("Evaluators should also be protected against simply endorsing a stated preference. Sharma and colleagues document sycophancy in assistant behavior and preference judgments. That work motivates withholding model names and a customer's proposed ranking during an independent assessment, while still giving reviewers the customer's actual instructions. The two added reviews here used that limited protection. It does not establish that the original edits were sycophantic. [6]"),
    p("Labs serving customers should treat preservation as a learned capability with its own evidence. General technical knowledge helps identify what is true. Prompt alignment additionally requires deciding whether expressing that truth would improve the authorized result. The target is reliable sensitivity to the customer's contract, including the ability to leave an adequate sentence alone."),
    page(),
    h("8. Evidence, procedure, and limits"),
    p("The original generation procedure used one fresh context for each requested route: gpt-6-astra, gpt-6.2-astra, gpt-6.2-sol, gpt-6.1-sol, and gpt-6.1-terra. High reasoning effort was requested in each case. The common wrapper supplied the original request and Git revision 31981c225e62e19e80b8bb227a4e2b067d5ed789, allowed supporting documents at that revision, and instructed agents to avoid the later reconciliation and peer outputs. Output paths differed by model label. Earlier conversation history was omitted. All five original outputs remain unchanged."),
    p("The source chat's pre-edit brief matches the retained Git version byte for byte. Applying the five retained patches reproduces the full outputs with verified SHA-256 hashes. All preserve 212 physical lines, blank-line positions, and four link destinations. Those checks support integrity and reconstruction. They do not establish that the changed sentences were appropriate. The word-token measurements use the documented Unicode expression and SequenceMatcher alignment with autojunk disabled, which does not guarantee a minimum edit distance."),
    p("The evaluation uses the original editing request and the author's subsequent clarification of appropriate scope. It covers all 36 changed physical lines, with mixed annotations where a passage combines repair and overreach. Two fresh AI review contexts saw anonymized variants and the same scope examples, with the author's tentative ranking withheld. The coordinator knew the identities and synthesized the final assessment. All reviews were AI-assisted. There is no human panel, inter-rater statistic, randomized trial, or independent customer-satisfaction measurement. The rubric and disagreements are retained in the supporting methods record, following the principle of an inspectable chain of evidence in case-study research. [8]"),
    p("One output per route cannot estimate typical behavior or failure probability. The routes' actual model sizes, training recipes, sampling settings, cost, and backend identities were not independently verified. A shared filesystem and service environment also limit claims of independence. The observed ordering applies to these artifacts under the stated criteria. General predictions concern future tests of intervention calibration, with no causal diagnosis of these models or frontier labs."),
    p("The durable corpus resides at _ref/algorithms-matrixModem/terminology-reconciliation-study/. It contains the input pair, original request, replay wrapper, patches, hashes, deterministic measurement script, and the complete alignment audit. The adjacent manuscript README gives reproduction commands. The size and linkage of the available documentation are recorded alongside the audit. The 36 changed lines provide detailed within-case evidence from five outputs, with no increase in the number of independent generation samples."),
    h("9. Conclusion"),
    p("Astra-6 best balances the demonstrated terminology repairs with preservation of this brief, although it still makes optional additions. Terra-6.1 and Sol-6.1 expose a meaningful trade-off between a small patch and preservation of specific guidance. Astra-6.2 and Sol-6.2 show how accurate reference content can become inappropriate intervention, while their legitimate addressing correction prevents a simplistic fewest-edits rule. The resulting research question is whether models can reliably calibrate intervention to the customer's requested scope. This case supplies concrete evidence and a testable account of what that capability would require."),
    page(),
    h("References"),
    p('[1] P. Singhal, T. Goyal, J. Xu, and G. Durrett. 2024. A Long Way to Go: Investigating Length Correlations in RLHF. <i>Conference on Language Modeling</i>. arXiv:2310.03716v2. <a href="https://arxiv.org/html/2310.03716v2">Inspected paper</a>.'),
    p('[2] Y. Dubois, B. Galambosi, P. Liang, and T. B. Hashimoto. 2024. Length-Controlled AlpacaEval: A Simple Way to Debias Automatic Evaluators. <i>Author preprint</i>, arXiv:2404.04475v1. This bibliography identifies the inspected version. <a href="https://arxiv.org/html/2404.04475v1">Paper</a>.'),
    p('[3] L. Gao, J. Schulman, and J. Hilton. 2023. Scaling Laws for Reward Model Overoptimization. <i>Proceedings of the 40th International Conference on Machine Learning</i>, PMLR 202, 10835-10866. <a href="https://proceedings.mlr.press/v202/gao23h.html">Publisher record</a>.'),
    p('[4] L. Ouyang et al. 2022. Training language models to follow instructions with human feedback. <i>Advances in Neural Information Processing Systems</i> 35. <a href="https://proceedings.nips.cc/paper_files/paper/2022/hash/b1efde53be364a73914f58805a001731-Abstract-Conference.html">Proceedings</a>.'),
    p('[5] J. Zhou, T. Lu, S. Mishra, S. Brahma, S. Basu, Y. Luan, D. Zhou, and L. Hou. 2023. Instruction-Following Evaluation for Large Language Models. <i>Author preprint</i>, arXiv:2311.07911v1. <a href="https://arxiv.org/html/2311.07911v1">Paper</a>.'),
    p('[6] M. Sharma et al. 2024. Towards Understanding Sycophancy in Language Models. <i>International Conference on Learning Representations</i>. <a href="https://proceedings.iclr.cc/paper_files/paper/2024/hash/0105f7972202c1d4fb817da9f21a9663-Abstract-Conference.html">Proceedings</a>.'),
    p('[7] J. Misra. 2016. Terminological inconsistency analysis of natural language requirements. <i>Information and Software Technology</i> 74, 183-193. DOI 10.1016/j.infsof.2015.11.006. Publisher abstract and indexed introduction consulted. <a href="https://doi.org/10.1016/j.infsof.2015.11.006">Publisher record</a>.'),
    p('[8] P. Runeson and M. Höst. 2009. Guidelines for conducting and reporting case study research in software engineering. <i>Empirical Software Engineering</i> 14, 131-164. DOI 10.1007/s10664-008-9102-8. <a href="https://link.springer.com/article/10.1007/s10664-008-9102-8">Publisher full text</a>.'),
    p('[9] H. W. Chung et al. 2024. Scaling Instruction-Finetuned Language Models. <i>Journal of Machine Learning Research</i> 25(70), 1-53. <a href="https://www.jmlr.org/papers/v25/23-0870.html">Article and paper</a>.'),
    p('[10] J. Hoffmann et al. 2022. An empirical analysis of compute-optimal large language model training. <i>Advances in Neural Information Processing Systems</i> 35. The paper PDF is titled <i>Training Compute-Optimal Large Language Models</i>. <a href="https://proceedings.neurips.cc/paper_files/paper/2022/hash/c1e2faff6f588870935f114ebe04a3e5-Abstract-Conference.html">Proceedings</a>.'),
    p('[11] C. Snell, J. Lee, K. Xu, and A. Kumar. 2025. Scaling LLM Test-Time Compute Optimally Can be More Effective than Scaling Parameters for Reasoning. <i>International Conference on Learning Representations</i>. <a href="https://proceedings.iclr.cc/paper_files/paper/2025/hash/1b623663fd9b874366f3ce019fdfdd44-Abstract-Conference.html">Proceedings</a>.'),
    p('[12] N. F. Liu, K. Lin, J. Hewitt, A. Paranjape, M. Bevilacqua, F. Petroni, and P. Liang. 2024. Lost in the Middle: How Language Models Use Long Contexts. <i>Transactions of the Association for Computational Linguistics</i> 12, 157-173. DOI 10.1162/tacl_a_00638. <a href="https://aclanthology.org/2024.tacl-1.9/">Article</a>.'),
    sub("Source documents and supplementary evidence"),
    p("The Matrix Modem brief and FSK specification are retained at their original revision in the research corpus. Their Git blob identifiers and SHA-256 hashes appear in provenance.json. alignment-audit.csv contains all 36 passage assessments, and alignment-method.md records the rubric, author feedback, anonymization mapping, review disagreement, case characteristics and sensitivity of the final ordering. The corpus preserves exact wording for inspection without relying on the interpretations in this article."),
]
