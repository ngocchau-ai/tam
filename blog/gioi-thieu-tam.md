# Giới thiệu Tam: chiếc kén nhỏ cho những bảng tra khổng lồ

*24/12/2026 · NgocChau-AI · [English](introducing-tam.md)*

Con tằm thu mình trong chiếc kén thật chặt trước khi mọc cánh. Tên dự án Tam bắt nguồn từ hình ảnh đó: nén một phần rất lớn của model ngôn ngữ vào một khoảng nhỏ, để nó có thể mở ra trên một chiếc máy tính bình thường.

Hôm nay chúng tôi mở phần giải nén, các chương trình đọc và định dạng file của Tam. Chúng tôi cũng mong cộng đồng góp sức đưa Tam lên máy Mac, máy ARM và GPU.

## Vấn đề: bảng tra lớn hơn cả model

Một số model mới có thêm một bảng tra khổng lồ bên cạnh mạng nơ-ron. Bảng của Qwen4-35B-A3B có 160 triệu dòng, tổng cộng 20,5 tỷ giá trị, chiếm 40,96 GB ở dạng BF16. Ngay cả bản 4 bit cũng nặng 11,52 GB, lớn hơn phần lõi đã nén mạnh chỉ còn 9,75 GB.

Bù lại, mỗi token chỉ cần vài dòng trong bảng. Vì vậy không cần bung cả bảng ra, chỉ cần lấy được bất kỳ dòng nào thật nhanh.

## Ý tưởng: nén chậm, mở nhanh

Tam nén theo kiểu bất đối xứng. Bộ nén bỏ nhiều thời gian tìm cách ghi tốt nhất cho từng nhóm 128 giá trị, và chỉ làm một lần. Bộ giải nén làm một lượng việc nhỏ, cố định, và chỉ làm với những dòng được đọc tới.

Mỗi nhóm luôn chiếm đúng 48 byte, tức 3 bit mỗi giá trị. Nhờ kích thước cố định, chỉ một phép nhân là biết dòng cần tìm nằm ở đâu. Các kỹ thuật bên dưới đều đã được biết đến rộng rãi: biến đổi Hadamard, lượng tử hoá theo lưới (trellis) và mã hoá khoảng (range coding).

Nửa còn lại là đưa bảng vào llama.cpp mà không phải sửa nó. Chương trình nhỏ `z3run` cho hệ thống thấy bảng nén như một file chỉ đọc bình thường. llama.cpp mở file như mọi khi, và từng dòng được giải nén đúng lúc nó được đọc.

## Kết quả đo được

| | Cả model ban đầu | Với Tam | Thay đổi perplexity |
|---|---|---|---|
| Qwen4-35B-A3B, lõi UD-IQ1_S của Unsloth | 21,27 GB | **17,43 GB** | **+0,49%** |
| Gemma 4 E2B, lõi Q4_K_M của Unsloth | 3,11 GB | **2,37 GB** | **-0,57%** (trong phạm vi sai số) |

Cả hai phép so sánh đều lấy mốc là cùng phần lõi đó với bảng ban đầu. Qwen đạt 98% tốc độ ban đầu trên máy ảo Linux và 97% trên laptop Windows.

Chúng tôi cũng yêu cầu model Qwen đã nén viết một trang web hoàn chỉnh bằng tiếng Việt, có bảng tìm kiếm và sắp xếp, biểu đồ, biểu mẫu kiểm tra dữ liệu và đồng hồ chạy. Trang hoạt động tốt, chỉ có vài lỗi nhỏ về nội dung.

## Những điều chúng tôi chưa biết

Tam là dự án thử nghiệm và còn nhiều chỗ trống:

- Văn bản dùng để đo perplexity còn ngắn, và chưa chạy bộ bài kiểm tra năng lực nào.
- Trong 60 câu hỏi tiếng Việt, có 3 câu trả lời lẫn một từ tiếng Trung. Model ban đầu cũng bị ở 2 trên 60 câu. Con số quá nhỏ để kết luận bảng nén có gây ảnh hưởng hay không.
- Mới chỉ chạy model trên CPU.
- Chưa thử trên máy thật sự chỉ có 16 GB bộ nhớ.

Nếu kết quả của bạn khác với chúng tôi, hãy cho chúng tôi biết.

## Phần nào mở, phần nào chưa

Phần giải nén, chương trình đọc cho Linux và Windows, định dạng file và một bảng thử được mở theo giấy phép Apache-2.0. Bộ nén hiện chưa công khai. Mọi thứ cần để chạy, kiểm tra hoặc chuyển Tam sang nền tảng khác đều đã có sẵn.

## Giúp Tam mọc cánh

Có ba việc cần đóng góp nhất:

1. **macOS.** Phần giải nén đã biên dịch được cho chip Apple nhưng chưa chạy thử trên máy Mac. Còn thiếu phần giúp hệ thống thấy bảng nén như một file.
2. **ARM.** Chương trình đọc cho Linux đã biên dịch và qua kiểm tra trên ARM64. Cần người chạy thử với model thật, và một bản giải nén nhanh hơn dùng NEON.
3. **GPU.** Các khối có cùng kích thước và độc lập với nhau, nên bộ giải nén viết bằng CUDA, Vulkan hoặc Metal có thể mở hàng nghìn khối cùng lúc. Hiện chưa ai viết phần này.

Bạn không cần bộ nén của chúng tôi để làm những việc trên. Trong kho có sẵn một bảng thử nhỏ, và chỉ một lệnh là biết bộ giải nén của bạn có chính xác hay không. Không lập trình cũng góp sức được: hãy chạy thử model trên máy của bạn và kể lại kết quả.

- Mã nguồn: [github.com/ngocchau-ai/tam](https://github.com/ngocchau-ai/tam)
- Danh sách việc: [CONTRIBUTING.md](../CONTRIBUTING.md)
- Model: [Qwen4-35b-NC-z3 trên Hugging Face](https://huggingface.co/ngocchau-ai/Qwen4-35b-NC-z3)

Tam có được là nhờ công sức của cộng đồng llama.cpp, nhóm Qwen, nhóm Gemma của Google và Unsloth.
