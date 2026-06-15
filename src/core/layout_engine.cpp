//Trong thằng LayoutEngine này, tôi sẽ viết mấy cái hàm nhận đống chữ thô từ Reader. 
//Xong tôi áp cái công thức chia 20 
//($\text{PDF}_{\text{pt}} = \frac{\text{Word}_{\text{Twips}}}{20}$) vô để tính ra cái tọa độ x, y 
//thực tế. Canh coi chữ nó chạy tới cuối lề tờ giấy chưa, đụng lề thì tự động cộng tọa độ y 
//dời xuống dòng. Tính xong xuôi thì nhét vô cái DocumentData ở trên.