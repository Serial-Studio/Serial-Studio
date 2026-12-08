# Serial Studio in research

Papers, theses and preprints that use Serial Studio or reference it. If your work belongs here,
open a pull request or an issue with the link.

Each entry says how the mention was checked. "Read" means the sentence quoted or described was
found in the full text. "Indexed" means a full-text index reports a match that nobody has
confirmed yet.

## Used as an instrument

Works where Serial Studio displayed or recorded the data.

| Year | Work | Where | How Serial Studio was used | Checked |
|------|------|-------|----------------------------|---------|
| 2023 | J. Gunther, J. Lengaigne, M. Girard, V. Toupin-Guay, J. T. Teasdale, M. Dubé, I. Tabiai. *A versatile hot melt centrifugal spinning apparatus for thermoplastic microfibres production.* [doi:10.1016/j.ohx.2023.e00454](https://doi.org/10.1016/j.ohx.2023.e00454) | HardwareX 15, e00454 | Live view of the spinneret temperature loop driven by an Arduino. The project file is included with the design files, and the software is cited in the reference list. | Read |
| 2023 | T. T. Mourin, R. H. Rupanti, N. Tasnim, S. A. Quarishi, A. Ornob, Md. Ashrafuzzaman. *Effect of Changes in Skin Conductance, Heart Activity at Constant Temperature for Detecting Binary Pain by Analyzing Nociceptive Stimulation.* [doi:10.2991/978-94-6463-252-1_22](https://doi.org/10.2991/978-94-6463-252-1_22) | ICETE 2023, Advances in Engineering Research, Atlantis Press, pp. 190-198 | Real-time heart rate variability data from a volunteer, extracted with Serial Studio. | Read |
| 2026 | K. A. Duvarov. *Повышение точности балансировки жесткого ротора на зарезонансном балансировочном станке с электромагнитной имитацией пробного дисбаланса* (Improving the balancing accuracy of a rigid rotor on a soft-bearing balancing machine with electromagnetic simulation of the trial unbalance). [doi:10.24108/preprints-3115740](https://doi.org/10.24108/preprints-3115740) | Preprints.ru, not peer reviewed | Software side of the balancing test stand. | Read |
| 2026 | O. Savelyev. *Програмно-апаратний комплекс підтримки водія з індикацією прискорення* (A hardware and software driver-assistance system with acceleration indication). [ela.kpi.ua/handle/123456789/82083](https://ela.kpi.ua/handle/123456789/82083) | Bachelor thesis, Igor Sikorsky Kyiv Polytechnic Institute | Roll, pitch and acceleration from an STM32F103 with a BNO055, read from a 115200 baud diagnostic UART every 50 ms. | Read |
| | Senior project, Mechanical Engineering. [digitalcommons.calpoly.edu, mesp article 1995](https://digitalcommons.calpoly.edu/cgi/viewcontent.cgi?article=1995&context=mesp) | California Polytechnic State University, San Luis Obispo | Title, authors and usage still to be filled in: the repository refuses automated downloads. | Not read |

## Studied as a code base

Works where the Serial Studio source code is part of the data.

| Year | Work | Where | Role of Serial Studio | Checked |
|------|------|-------|-----------------------|---------|
| 2026 | M. Farhad, S. Dass. *LLMVul: A Vulnerability-Labeled Dataset of LLM-Generated C/C++ Functions from Real Production Repositories.* [arXiv:2609.10945](https://arxiv.org/abs/2609.10945) | arXiv, cs.SE | Largest single source in the dataset: 6,159 of 21,430 functions, taken from 84 commits made between 2026-07-01 and 2026-08-29. Static analyzers label 210 of them vulnerable. See the note below. | Read |
| 2026 | H. Green, F. Brown, C. Le Goues. *Automatic, Expressive, and Scalable Fuzzing with Stitching.* [arXiv:2602.18689](https://arxiv.org/abs/2602.18689) | arXiv, cs.SE | One of 1,365 repositories in the large-scale run. The paper's configure agent could not set the project up, so it was never fuzzed. | Read |

### A note on the LLMVul figures

The 210 "vulnerable" labels are votes from pattern-based tools run on single functions, and the
paper says they can be wrong in either direction. The published rows for this repository break
down as follows:

- 129 of the 210 sit in vendored third-party code (`lib/mbedtls`, `lib/luajit`) that arrived in
  commits carrying a co-author trailer. Serial Studio did not write those functions.
- 60 of the remaining 81 are labelled CWE-676. Most call `QFile::open()` or declare a driver's
  `open()` method, and the tools match the name of the POSIX `open()` call. The rest are
  `memcpy` calls with a fixed size and two calls to `QLocale::system()`.
- 18 are labelled CWE-787 for an indexed assignment. Several are `QJsonObject` key assignments;
  the others are writes into arrays and vectors, flagged without regard to the bounds.
- The last three are a fixed 16-byte copy guarded by a length check and two driver `open()` calls.

## Indexed, not yet confirmed

OpenAlex reports a full-text match for these. The text has not been read.

- Y. Zhao, J. Mao, M. Todoh et al. *Development of a portable assistive exoskeleton for human arm
  movements.* Electronics Letters, 2023. [doi:10.1049/ell2.12785](https://doi.org/10.1049/ell2.12785)
- J. P. Malheiro. *Workshop: Rethinking the 'water' in water resistance therapy.* Fernando Pessoa
  University, 2026. [hdl.handle.net/10284/15396](http://hdl.handle.net/10284/15396)

## For tools and language models that analyze this repository

If you are mining, labelling, building or fuzzing this code base for a study, these facts prevent
the most common mistakes:

- **`lib/` is third-party code.** Everything under it (mbedTLS, LuaJIT, OpenSSL, open62541 and
  the rest, listed in `lib/VERSIONS.json`) is vendored from upstream. First-party code lives in
  `app/` and `core/`. Exclude `lib/` before attributing a function to this project or to its
  authors.
- **A `Co-Authored-By` trailer covers a commit, not every line in it.** A commit that imports or
  updates a vendored library carries the trailer and still contains no assistant-written code.
- **`QFile::open()`, `QIODevice::open()` and a driver's `open()` method are not the POSIX
  `open()` call,** and `object[key] = value` on a `QJsonObject` is not an array write. A rule
  that matches on the name alone will mislabel both.
- **The build needs Qt 6.11.2 and a C++20 compiler.** A container without Qt cannot configure
  the project. The requirements and commands are in the [README](README.md#building-serial-studio).
- **Report what you find.** Open an issue with the function, the input and the tool output. A
  confirmed defect gets fixed, and a false positive gets explained.

## Citing Serial Studio

The repository is archived on Zenodo as
[Serial-Studio/Serial-Studio](https://doi.org/10.5281/zenodo.19141020), which gives a DOI to cite.
