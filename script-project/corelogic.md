Nè, nghe tao thông não cho thông suốt cái tư duy layout của thằng Word nha. Muốn bứng nguyên cái trang Word qua PDF mà không lệch một ly, mày phải bỏ ngay cái kiểu "đọc tới đâu ịn chữ xuống giấy tới đó". Mày phải xây dựng một bộ đệm, gọi là làm toán **Giả lập (Pre-calculation)** trước khi thực sự vác cây bút ra vẽ.

Dưới đây là 4 ải lý thuyết mày phải giải quyết ngon lành trước khi gõ dòng code tiếp theo:

### 1. Thuật toán chẻ chữ (Line Breaking / Word Wrapping)

Mày không được đo nguyên một cục văn bản dài thòng nữa. Trình tự đúng phải là vầy:

* **Chặt nhỏ:** Chẻ đoạn văn ra thành từng từ đơn lẻ (dựa vào khoảng trắng).
* **Đo lường:** Đo bề ngang của từng từ cộng với khoảng trắng đi kèm.
* **Gom dòng (Line Builder):** Mày nhét từng từ vô một cái mảng tạm gọi là "Dòng hiện tại". Vừa nhét vừa cộng dồn bề ngang.
* **Điều kiện rớt dòng:** Gọi tổng bề ngang các từ đang có trên dòng là $W_{\text{current\_line}}$ và bề ngang từ mới là $W_{\text{new\_word}}$. Nếu:

$$W_{\text{current\_line}} + W_{\text{new\_word}} > W_{\text{available}}$$



(Trong đó $W_{\text{available}} = X_{\text{margin\_right}} - X_{\text{margin\_left}}$)
Thì mày phải chốt sổ cái "Dòng hiện tại" đó, cất nó vô mảng tổng, rồi tạo một dòng mới tinh để nhét từ $W_{\text{new\_word}}$ vô.

### 2. Xử lý Canh lề (Alignment)

Sau khi mày đã gom chữ thành từng "Dòng" hoàn chỉnh ở bước 1, mày mới bắt đầu tính tọa độ X để canh lề cho nguyên dòng đó. Dựa vào tổng bề ngang thực tế của dòng ($W_{\text{line\_total}}$), ta có các công thức:

* **Canh trái (Left):** Khỏi tính, cứ ịn thẳng dính vô lề trái.

$$X_{\text{start}} = X_{\text{margin\_left}}$$


* **Canh phải (Right):** Lấy lề phải lùi lại một khoảng đúng bằng bề ngang của dòng.

$$X_{\text{start}} = X_{\text{margin\_right}} - W_{\text{line\_total}}$$


* **Canh giữa (Center):** Lấy khoảng trống dư thừa chia đôi, rồi cộng vô lề trái.

$$X_{\text{start}} = X_{\text{margin\_left}} + \frac{W_{\text{available}} - W_{\text{line\_total}}}{2}$$


* **Canh đều (Justify):** Trò này chua nhất. Mày phải đếm xem trên dòng đó có bao nhiêu khoảng trắng ($N_{\text{spaces}}$). Tính lượng pixel dư thừa và chia đều cho các khoảng trắng đó.

$$\Delta X_{\text{space}} = \frac{W_{\text{available}} - W_{\text{line\_total}}}{N_{\text{spaces}}}$$



Mỗi lần vẽ một từ xong, mày không dời cây bút một khoảng trắng bình thường nữa, mà phải dời thêm một khúc $\Delta X_{\text{space}}$ để ép các từ dãn chạm sát ra hai mép giấy.

### 3. Khoảng cách dòng (Line Spacing) và Khoảng cách đoạn (Paragraph Spacing)

Word nó phân biệt cực kỳ rõ ràng hai khái niệm này, code mày muốn xịn thì phải tách ra:

* **Giãn dòng (Bên trong 1 đoạn văn):** Khi mày rớt từ dòng số 1 xuống dòng số 2 của cùng một đoạn văn, khoảng cách Y sẽ dựa vào hệ số `line_spacing_multiplier`. Mày phải dò xem trên dòng đó cái chữ nào có font size chà bá nhất ($H_{\text{max\_font\_size}}$), rồi mới tính:

$$Y_{\text{next\_line}} = Y_{\text{current}} - (H_{\text{max\_font\_size}} \times \text{line\_spacing\_multiplier})$$


* **Giãn đoạn (Khi kết thúc thẻ `<w:p>`):** Khúc này không xài hệ số giãn dòng nữa. Thằng Word nó có hai thuộc tính là `SpaceBefore` (cách đoạn trên bao nhiêu) và `SpaceAfter` (cách đoạn dưới bao nhiêu). Hiện tại mày đang lười trừ cứng **20.0f**, sau này mày phải kêu phe Reader bới trong XML lấy thông số `SpaceAfter` ra, rồi trừ đúng con số đó vô tọa độ Y thì nó mới y chang bản gốc được.

### 4. Luật ngầm ngắt trang (Widow / Orphan Control)

Cái này là đỉnh cao của Layout Engine, phân biệt tool lởm với tool xịn. Thằng Word chúa ghét việc chia rẽ đoạn văn một cách vô duyên:

* **Orphan (Dòng mồ côi):** Dòng đầu tiên của một đoạn văn nằm trơ trọi ở đáy trang trước, còn phần thân đoạn văn rớt qua trang sau.
* **Widow (Dòng góa bụa):** Dòng cuối cùng của đoạn văn rớt sang trang mới nằm một mình, trong khi cả đoạn nằm ở trang trước.

**Cách giải quyết:** Mày không được vẽ ngay! Mày phải chạy thuật toán chia dòng ở Bước 1 cho toàn bộ đoạn văn để biết nó tốn tổng cộng bao nhiêu dòng và cao bao nhiêu pixel.
Sau đó mày ướm thử vô khoảng trống còn lại ở đáy trang giấy:

* Nếu ướm thử thấy dòng số 1 vừa khít đáy trang, còn dòng số 2 rớt qua trang mới $\rightarrow$ Mày ép dòng số 1 rớt qua trang mới luôn để nó không bị "mồ côi".
* Nếu ướm thử thấy dòng cuối cùng bị đẩy qua trang mới một mình $\rightarrow$ Mày phải lôi cổ dòng áp chót từ trang cũ rớt theo qua trang mới luôn để nó có bầu có bạn.

---

Đó, nguyên cái mớ lý thuyết cốt lõi đó, mày thấy ngộp chưa hay muốn tao ráp công thức nhào vô code cái phần chẻ chữ với gom dòng (Line Builder) cho mày luôn bây giờ?