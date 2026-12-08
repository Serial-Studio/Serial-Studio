# Serial Studio in research

Papers, theses and preprints that use Serial Studio or reference it. If your work belongs here,
open a pull request or an issue with the link.

Every entry was read in full text, except those under
[Closed access, not verified](#closed-access-not-verified).

## Used as an instrument

Works where Serial Studio displayed or recorded the data.

| Year | Work | Where | How Serial Studio was used |
|------|------|-------|----------------------------|
| 2023 | J. Gunther, J. Lengaigne, M. Girard, V. Toupin-Guay, J. T. Teasdale, M. Dubé, I. Tabiai. *A versatile hot melt centrifugal spinning apparatus for thermoplastic microfibres production.* [doi:10.1016/j.ohx.2023.e00454](https://doi.org/10.1016/j.ohx.2023.e00454) | HardwareX 15, e00454 | Live view of the spinneret temperature loop driven by an Arduino. The project file is included with the design files, and the software is cited in the reference list. |
| 2023 | Y. Zhao, J. Mao, M. Todoh. *Development of a portable assistive exoskeleton for human arm movements.* [doi:10.1049/ell2.12785](https://doi.org/10.1049/ell2.12785) | Electronics Letters 59(10) | The human-machine interface of the exoskeleton: arm movement status shown in real time to the user and the doctor. Cited in the reference list. |
| 2023 | T. T. Mourin, R. H. Rupanti, N. Tasnim, S. A. Quarishi, A. Ornob, Md. Ashrafuzzaman. *Effect of Changes in Skin Conductance, Heart Activity at Constant Temperature for Detecting Binary Pain by Analyzing Nociceptive Stimulation.* [doi:10.2991/978-94-6463-252-1_22](https://doi.org/10.2991/978-94-6463-252-1_22) | ICETE 2023, Advances in Engineering Research, Atlantis Press, pp. 190-198 | Real-time heart rate variability data from a volunteer, extracted with Serial Studio. |
| 2024 | M. Liu, X. Zhang, X. Wang, Z. Wei, X. Cheng. *Design of a Real-Time Weighing System for Seed Box Allowance.* [doi:10.1590/1809-4430-eng.agric.v44e20240041/2024](https://doi.org/10.1590/1809-4430-eng.agric.v44e20240041/2024) | Engenharia Agrícola 44 | The operator interface of the weighing system, configured through a JSON project and chosen because it is simple to operate. It displays the fixed-format data the microcontroller sends over the serial port and stores it. |
| 2025 | N. Heiskanen. *Tiedonkeruujärjestelmän toteuttaminen kuorma-autoon* (Implementing a data acquisition system for a truck). [theseus.fi/handle/11111/295265](https://www.theseus.fi/handle/11111/295265) | Bachelor thesis, Turku University of Applied Sciences | The data acquisition software for a truck's SAE J1708/J1587 bus, read through an RS-485 converter. Serial Studio has its own section of the thesis, followed by one on the JavaScript frame parser written for it. |
| 2026 | P. Pestana. *Rethinking the 'Water' in Water Resistance Therapy: Electroglottographic and Aerodynamic Effects of Phonation Through Non-Newtonian Fluids.* [bdigital.ufp.pt](https://bdigital.ufp.pt/entities/publication/2254fed4-d16c-4033-a41a-ef47fa2aaf3f) | Workshop, Fernando Pessoa University | Intraoral pressure recording from a PCE-P01 pressure meter, with Serial Studio Pro 3.2.6. |
| 2026 | K. A. Duvarov. *Повышение точности балансировки жесткого ротора на зарезонансном балансировочном станке с электромагнитной имитацией пробного дисбаланса* (Improving the balancing accuracy of a rigid rotor on a soft-bearing balancing machine with electromagnetic simulation of the trial unbalance). [doi:10.24108/preprints-3115740](https://doi.org/10.24108/preprints-3115740) | Preprints.ru, not peer reviewed | Software side of the balancing test stand. |
| 2026 | O. Savelyev. *Програмно-апаратний комплекс підтримки водія з індикацією прискорення* (A hardware and software driver-assistance system with acceleration indication). [ela.kpi.ua/handle/123456789/82083](https://ela.kpi.ua/handle/123456789/82083) | Bachelor thesis, Igor Sikorsky Kyiv Polytechnic Institute | Roll, pitch and acceleration from an STM32F103 with a BNO055, read from a 115200 baud diagnostic UART every 50 ms. |
| 2026 | R. Boister, Z. Chung, M. Koretz, T. Lum. *Desktop Dynamometer: Final Design Review.* [digitalcommons.calpoly.edu, mesp article 1995](https://digitalcommons.calpoly.edu/cgi/viewcontent.cgi?article=1995&context=mesp) | Senior project, Mechanical Engineering, California Polytechnic State University, San Luis Obispo | The primary user interface of a small-motor dynamometer. A Teensy 4.1 sends RPM, torque, power, current and actuator status over USB at 100 Hz; Serial Studio plots them live and exports the CSV used for the torque-speed and power-speed curves. The user manual lists it as required software. |

## Extended or built upon

Works that modify the Serial Studio source code.

| Year | Work | Where | What was built |
|------|------|-------|----------------|
| 2025 | R. L. Šmíd. *Palubní dotykový panel pro experimentální elektrický automobil* (On-board touch panel for an experimental electric car). [theses.cz/id/fw9nmk](https://theses.cz/id/fw9nmk/) | Master's thesis, Technical University of Liberec | Chosen as the base of the infotainment and diagnostic system of the eŠus experimental car, after a review of Qt, LVGL and Flutter and of commercial systems, for its openness, modularity and extensibility. The thesis adds a SocketCAN driver, DBC file loading and a translation of CAN messages into Serial Studio groups, then tests it against the car's battery management unit. Cited in the reference list. |

## Mentioned or compared

| Year | Work | Where | Context |
|------|------|-------|---------|
| 2025 | P. Jiruše. *Software pro vizualizaci dat a konfiguraci zařízení s využitím sériové komunikace* (Software for data visualization and device configuration over serial communication). [dk.upce.cz/handle/10195/84982](https://dk.upce.cz/handle/10195/84982) | Master's thesis, University of Pardubice | Reviewed in its own section as the closest existing tool to the in-house application the thesis builds, with a screenshot. The author calls it a general tool for many embedded devices and notes that its widgets are predefined and that it cannot configure the company's devices. Cited in the reference list. |
| 2026 | P. M. Adhi, M. Mustaqima. *Pengembangan Perangkat Lunak Serial Monitor Berbasis Web Menggunakan Streamlit untuk Akuisisi Data Mikrokontroler* (A web-based serial monitor built with Streamlit for microcontroller data acquisition). [prosiding.pnj.ac.id](https://prosiding.pnj.ac.id/index.php/sniv/article/view/6442) | Seminar Nasional Inovasi Vokasi 5, pp. 76-85, Politeknik Negeri Jakarta | Named as an existing alternative: more features in the paid edition, limited to the desktop. |

## Closed access, not verified

These works are behind a paywall or a login, so they could not be read and how they use
Serial Studio could not be verified. Each is listed with the excerpt Google Scholar shows for it.
If you have access to one, or wrote it, a pull request that confirms or corrects the entry is
welcome.

| Year | Work | Where | Excerpt shown by Google Scholar |
|------|------|-------|---------------------------------|
| 2023 | B. Bunt, K. Wright, B. Davis. *Developing a Low-Cost Instrumented Heat Transfer Apparatus for Measuring Thermal Conductivity Using Steady-State Methods.* [doi:10.1115/imece2023-114015](https://doi.org/10.1115/imece2023-114015) | ASME IMECE 2023, Volume 10: Heat Transfer and Thermal Engineering | "open-source software, such as Serial Studio can be used" |
| 2023 | 박희담, 박재규, 이현. *Skycrane 구조를 이용한 캔위성의 연착륙* (Soft landing of a CanSat using a skycrane structure). | Korean Society for Aeronautical and Space Sciences, conference abstracts (DBpia) | "Serial Studio 는 오픈소스 소프트웨어로 목적에 맞게 데이터 패킷을 설계할 수 있다" |
| 2024 | B. Bunt, K. Wright, B. Davis. *Improvement of a Low-Cost Apparatus for Measuring Thermal Conductivities of Solids at Steady-State.* [doi:10.1115/ht2024-131904](https://doi.org/10.1115/ht2024-131904) | ASME 2024 Heat Transfer Summer Conference | "observing the live monitor in Serial Studio" |
| 2024 | B. K. Bunt. *Development of Low Cost Apparatuses for Measuring Thermal Conductivity of Natural and Synthetic Materials Using Steady-State Methods.* [abstract, cooper.edu](https://cooper.edu/sites/default/files/uploads/assets/engineering/files/2024/Graduate%20Student%20Abstracts/Brandon%20Bunt%20ME%20'24.pdf) | Master of Engineering thesis, The Cooper Union, 2024. Full text on ProQuest | "open-source software such as Serial Studio" |
| 2025 | B. Wu, K. Li, L. Wang, Y. Yang, K. Yin, M. Nie, L. Sun. *Ultra-sensitive flexible accelerometer based on PVDF for self-powered wireless sensing system.* [doi:10.1016/j.sna.2025.116908](https://doi.org/10.1016/j.sna.2025.116908) | Sensors and Actuators A: Physical 394 | "through the visualization software Serial Studio on a computer" |
| 2026 | B. Moughon, G. Tucker, M. Sibert, C. Santarelli, D. Dow, G. Ma, S. M. S. Basnet. *Automatic Yaw and Blade Pitch Control System for a Residential Scale Wind Turbine.* [doi:10.1109/naps73692.2026.11799906](https://doi.org/10.1109/naps73692.2026.11799906) | 58th North American Power Symposium (IEEE) | "Serial Studio, a real-time serial data plotting application" |
| 2026 | M.-C. Tsai, C.-C. Peng. *Nonlinear PI-Type Speed Control Design and Its Application to Monitoring of a Cooling Fan System With Perturbations.* [doi:10.1109/tie.2026.3658635](https://doi.org/10.1109/tie.2026.3658635), [NCKU record](https://researchoutput.ncku.edu.tw/en/publications/nonlinear-pi-type-speed-control-design-and-its-application-to-mon/) | IEEE Transactions on Industrial Electronics 73 | "control system are visualized using Serial Studio" |

## Studied as a code base

Works where the Serial Studio source code is part of the data.

| Year | Work | Where | Role of Serial Studio |
|------|------|-------|-----------------------|
| 2026 | M. Farhad, S. Dass. *LLMVul: A Vulnerability-Labeled Dataset of LLM-Generated C/C++ Functions from Real Production Repositories.* [arXiv:2609.10945](https://arxiv.org/abs/2609.10945) | arXiv, cs.SE | Largest single source in the dataset: 6,159 of 21,430 functions, taken from 84 commits made between 2026-07-01 and 2026-08-29. Static analyzers label 210 of them vulnerable. See the note below. |
| 2026 | H. Green, F. Brown, C. Le Goues. *Automatic, Expressive, and Scalable Fuzzing with Stitching.* [arXiv:2602.18689](https://arxiv.org/abs/2602.18689) | arXiv, cs.SE | One of 1,365 repositories in the large-scale run. The paper's configure agent could not set the project up, so it was never fuzzed. |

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
- **To fuzz the parsers, use the container.** `scripts/fuzz/Dockerfile` builds every fuzz target
  without the application, and one command runs them; see
  [app/tests/fuzz/README.md](app/tests/fuzz/README.md).
- **Report what you find.** Open an issue with the function, the input and the tool output. A
  confirmed defect gets fixed, and a false positive gets explained.

## Citing Serial Studio

The repository is archived on Zenodo as
[Serial-Studio/Serial-Studio](https://doi.org/10.5281/zenodo.19141020), which gives a DOI to cite.
The citation metadata is in [CITATION.cff](CITATION.cff); on GitHub, "Cite this repository" in
the sidebar exports it as BibTeX or APA.
