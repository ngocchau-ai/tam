# Tam

[English](README.md) · [Bài giới thiệu](blog/gioi-thieu-tam.md) · [Định dạng file](docs/FORMAT.md) · [Đóng góp](CONTRIBUTING.md)

**Chạy các model ngôn ngữ có bảng tra khổng lồ từ một bảng chỉ tốn 3 bit mỗi giá trị, bằng llama.cpp nguyên bản.**

*Tam* là con *tằm*. Con tằm thu mình trong chiếc kén nhỏ và chặt, rồi bước ra với đôi cánh.

> **Bản thử nghiệm.** Tam là dự án thử nghiệm quy trình nén bất đối xứng của NgocChau-AI: nén chậm và chỉ làm một lần, giải nén nhanh và làm khi cần. Dự án dành cho việc trải nghiệm và đánh giá, chưa dành cho môi trường vận hành thật.

## Tam làm gì

Một số model mới có thêm một bảng tra rất lớn bên cạnh mạng nơ-ron (`per_layer_token_embd` trong file GGUF). Riêng bảng của Qwen4-35B-A3B đã chiếm 40,96 GB ở dạng BF16, trong khi mỗi token chỉ cần vài dòng.

Tam lưu bảng này trong file `.z3` với 3 bit mỗi giá trị. Chương trình `z3run` cho llama.cpp thấy nó như một file GGUF chỉ đọc bình thường, và chỉ giải nén những dòng được đọc tới. Không phải sửa llama.cpp, cũng không bung gì ra ổ đĩa.

| | Bảng ban đầu | Bảng với Tam | Cả model ban đầu | Cả model với Tam |
|---|---|---|---|---|
| Qwen4-35B-A3B (lõi UD-IQ1_S của Unsloth) | 11,52 GB (IQ4_NL) | **7,68 GB** | 21,27 GB | **17,43 GB** |
| Gemma 4 E2B (lõi Q4_K_M của Unsloth) | 1,61 GB (Q5_K) | **0,88 GB** | 3,11 GB | **2,37 GB** |

Model Qwen có thể tải tại [ngocchau-ai/Qwen4-35b-NC-z3](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3). Bảng Gemma chỉ làm để thử, chưa phát hành.

## Kết quả

Mức thay đổi perplexity so với model ban đầu, cùng lõi; càng thấp càng tốt. Đo trên CPU, ngữ cảnh 256, 32 đoạn mỗi loại văn bản, llama.cpp chính thức `d5805a3` trên Linux.

| | Toán | Tiếng Việt | Mã nguồn | Wikitext | Trung bình nhân |
|---|---|---|---|---|---|
| Qwen4-35B-A3B | +0,62% | -0,01% | +0,72% | +0,62% | **+0,49%** |
| Gemma 4 E2B | +0,55% | +1,14% | -1,02% | -2,90% | **-0,57%** |

Tốc độ sinh chữ của Qwen với 4 luồng: 5,53 → 5,44 token/giây trên máy ảo Linux, 11,42 → 11,04 token/giây trên laptop Windows (i5-12450H).

Các con số này chỉ cho biết ảnh hưởng của bảng nén, không cho biết phần lõi đã mất bao nhiêu so với model gốc. Văn bản đo còn ngắn (8.192 token mỗi loại) và chưa chạy bộ bài kiểm tra năng lực nào. Kết quả Gemma có sai số lớn (khoảng tin cậy 95% là ±1,6 đến ±3,1 điểm mỗi loại), nên chỉ nên hiểu là "chưa đo thấy suy giảm", không phải là tốt hơn.

## Tình trạng

| Nền tảng | Giải nén | Chạy với llama.cpp |
|---|---|---|
| Linux x86-64 | chạy được | chạy được, đã thử với model đầy đủ |
| Windows x86-64 | chạy được | chạy được, đã thử với model Qwen đầy đủ |
| Linux ARM64 | kiểm tra tự động | đã kiểm tra tự động phần hiện file; chưa thử với model thật |
| macOS (chip Apple) | kiểm tra tự động | **chưa có, cần người giúp** |
| Giải nén trên GPU | **chưa có, cần người giúp** | phần lõi mới chỉ thử trên CPU (`-ngl 0`) |

Cách biên dịch và chạy có trong [README tiếng Anh](README.md#use).

## Phần nào được mở

Phần giải nén, chương trình đọc và định dạng file được mở theo giấy phép Apache-2.0. Bộ nén tạo ra file `.z3` không công khai. Nếu bạn muốn nén một model nào đó, hãy mở issue.

## Cần người góp sức

Chúng tôi tìm người đưa Tam lên **macOS, ARM và GPU**. Xem [CONTRIBUTING.md](CONTRIBUTING.md). Bạn có thể viết issue và pull request bằng tiếng Việt.
