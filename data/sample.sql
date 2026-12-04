-- Helium sample data. Read and executed at runtime ONLY when explicitly
-- requested (--seed). This file is the sole source of sample/business
-- data; no sample data is hard-coded in the application code.
-- Reproduces the design-kit sample business (marked sample=1 where the
-- schema supports it), including journals and stock movements.
BEGIN;
-- schema_migrations: 1 rows
INSERT OR IGNORE INTO schema_migrations(version,applied_at) VALUES(1,'2026-12-04 16:25:37');
-- businesses: 1 rows
INSERT OR IGNORE INTO businesses(id,name,currency,sample) VALUES(1,'فروشگاه آریا','toman',1);
-- fiscal_periods: 1 rows
INSERT OR IGNORE INTO fiscal_periods(id,name,start_date,end_date,closed) VALUES(1,'۱۴۰۵','2026-03-21','2027-03-20',0);
-- users: 2 rows
INSERT OR IGNORE INTO users(id,username,role,active) VALUES(1,'مدیر','مالک',1);
INSERT OR IGNORE INTO users(id,username,role,active) VALUES(2,'فروشنده','فروش',1);
-- settings: 5 rows
INSERT OR REPLACE INTO settings(key,value) VALUES('business_name','فروشگاه آریا');
INSERT OR REPLACE INTO settings(key,value) VALUES('fiscal_year','۱۴۰۵');
INSERT OR REPLACE INTO settings(key,value) VALUES('currency','تومان');
INSERT OR REPLACE INTO settings(key,value) VALUES('sample_data','1');
INSERT OR REPLACE INTO settings(key,value) VALUES('owner_username','مدیر');
INSERT OR REPLACE INTO settings(key,value) VALUES('latest_sale_id','6');
-- accounts: 15 rows
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(1,'1100','صندوق و بانک','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(2,'1200','چک‌های دریافتی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(3,'1300','حساب‌های دریافتنی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(4,'1400','موجودی کالا','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(5,'1500','مالیات ورودی','دارایی','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(6,'2100','حساب‌های پرداختنی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(7,'2200','چک‌های پرداختی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(8,'2300','مالیات خروجی','بدهی','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(9,'3100','سرمایه و افتتاحیه','حقوق مالکانه','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(10,'4100','درآمد فروش','درآمد','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(11,'4110','برگشت از فروش','درآمد','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(12,'4200','سایر درآمدها','درآمد','بستانکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(13,'5100','بهای تمام‌شده کالای فروش‌رفته','هزینه','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(14,'5200','هزینه‌های عملیاتی','هزینه','بدهکار');
INSERT OR IGNORE INTO accounts(id,code,name,grp,nature) VALUES(15,'5300','تعدیل موجودی','هزینه','بدهکار');
-- contacts: 3 rows
INSERT OR IGNORE INTO contacts(id,code,name,name_norm,company,kind,phone,mobile,national_id,address,notes,credit_limit,archived,sample) VALUES(1,'1001','علی رضایی','علی رضایی','','customer','09121234567','09121234567','','','',10000000,0,1);
INSERT OR IGNORE INTO contacts(id,code,name,name_norm,company,kind,phone,mobile,national_id,address,notes,credit_limit,archived,sample) VALUES(2,'1002','شرکت آریا','شرکت آریا','','supplier','02144223311','02144223311','','','',0,0,1);
INSERT OR IGNORE INTO contacts(id,code,name,name_norm,company,kind,phone,mobile,national_id,address,notes,credit_limit,archived,sample) VALUES(3,'1003','سارا احمدی','سارا احمدی','','both','09351234567','09351234567','','','',0,0,1);
-- products: 4 rows
INSERT OR IGNORE INTO products(id,sku,barcode,name,name_norm,category,unit,is_service,purchase_price,sale_price,tax_bps,low_stock_milli,active,sample) VALUES(1,'SKU-01','','کابل HDMI','کابل HDMI','','عدد',0,150000,250000,0,10000,1,1);
INSERT OR IGNORE INTO products(id,sku,barcode,name,name_norm,category,unit,is_service,purchase_price,sale_price,tax_bps,low_stock_milli,active,sample) VALUES(2,'SKU-02','','ماوس بی‌سیم','ماوس بیسیم','','عدد',0,300000,450000,0,5000,1,1);
INSERT OR IGNORE INTO products(id,sku,barcode,name,name_norm,category,unit,is_service,purchase_price,sale_price,tax_bps,low_stock_milli,active,sample) VALUES(3,'SKU-03','','کیبورد USB','کیبورد USB','','عدد',0,480000,680000,0,5000,1,1);
INSERT OR IGNORE INTO products(id,sku,barcode,name,name_norm,category,unit,is_service,purchase_price,sale_price,tax_bps,low_stock_milli,active,sample) VALUES(4,'SKU-04','','آداپتور','آداپتور','','عدد',0,200000,320000,0,5000,1,1);
-- warehouses: 2 rows
INSERT OR IGNORE INTO warehouses(id,code,name,sellable,active) VALUES(1,'W01','انبار اصلی',1,1);
INSERT OR IGNORE INTO warehouses(id,code,name,sellable,active) VALUES(2,'W02','انبار معیوب',0,1);
-- cash_accounts: 2 rows
INSERT OR IGNORE INTO cash_accounts(id,name,kind,active) VALUES(1,'صندوق اصلی','cash',1);
INSERT OR IGNORE INTO cash_accounts(id,name,kind,active) VALUES(2,'بانک ملت','bank',1);
-- document_sequences: 10 rows
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(0,101);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(1,102);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(2,102);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(3,102);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(5,102);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(6,103);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(7,103);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(9,104);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(10,103);
INSERT OR IGNORE INTO document_sequences(kind,next_number) VALUES(12,103);
-- documents: 15 rows
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(1,12,'J-101','posted',1,NULL,'2026-11-22',NULL,5000000,0,0,NULL,NULL,'مانده افتتاحیه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(2,12,'J-102','posted',2,NULL,'2026-11-22',NULL,8000000,0,0,NULL,NULL,'مانده افتتاحیه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(3,9,'J-101','posted',NULL,1,'2026-11-22',NULL,9300000,0,0,NULL,NULL,'افتتاحیه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(4,9,'J-102','posted',NULL,1,'2026-11-22',NULL,4800000,0,0,NULL,NULL,'افتتاحیه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(5,9,'J-103','posted',NULL,1,'2026-11-22',NULL,2400000,0,0,NULL,NULL,'افتتاحیه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(6,1,'F-101','posted',1,1,'2026-12-01','2026-12-22',2500000,80000,0,NULL,'sample-sale-1','فروش کالا',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(7,6,'P-101','posted',1,NULL,'2026-12-02',NULL,500000,0,0,NULL,'sample-pay-1','دریافت',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(8,3,'R-101','posted',1,1,'2026-12-03',NULL,500000,0,0,6,'sample-return-1','عدم نیاز',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(9,2,'B-101','posted',2,1,'2026-11-30','2027-01-05',2700000,0,0,NULL,'sample-purchase-1','خرید کالا',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(10,6,'P-102','posted',2,NULL,'2026-12-02',NULL,1000000,0,0,NULL,'sample-pay-2','پرداخت',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(11,5,'Q-101','draft',3,1,'2026-12-04',NULL,500000,0,0,NULL,'sample-quote-1','پیش‌فاکتور',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(12,7,'E-101','posted',NULL,NULL,'2026-11-22',NULL,6000000,0,0,NULL,NULL,'اجاره فروشگاه',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(13,7,'E-102','posted',NULL,NULL,'2026-11-26',NULL,500000,0,0,NULL,NULL,'درآمد خدمات جانبی',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(14,10,'C-101','posted',1,NULL,'2026-12-22','2026-12-22',5000000,0,0,NULL,NULL,'8214',1,1,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO documents(id,kind,number,status,contact_id,warehouse_id,date,due_date,total,discount,tax,original_document_id,idempotency_key,note,revision,sample,created_at) VALUES(15,10,'C-102','posted',2,NULL,'2027-01-05','2027-01-05',8000000,0,0,NULL,NULL,'9211',1,1,'2026-12-04 16:25:37');
-- document_lines: 7 rows
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(1,6,1,4000,250000,1000000,600000,NULL);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(2,6,2,2000,450000,900000,600000,NULL);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(3,6,3,1000,680000,680000,480000,NULL);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(4,8,1,2000,250000,500000,300000,1);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(5,9,1,10000,150000,1500000,1500000,NULL);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(6,9,2,4000,300000,1200000,1200000,NULL);
INSERT OR IGNORE INTO document_lines(id,document_id,product_id,qty_milli,unit_price,line_total,cost_total,original_line_id) VALUES(7,11,1,2000,250000,500000,0,NULL);
-- stock_movements: 9 rows
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(1,3,1,1,'2026-11-22','افتتاحیه',62000,9300000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(2,4,2,1,'2026-11-22','افتتاحیه',16000,4800000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(3,5,3,1,'2026-11-22','افتتاحیه',5000,2400000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(4,6,1,1,'2026-12-01','sale',-4000,-600000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(5,6,2,1,'2026-12-01','sale',-2000,-600000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(6,6,3,1,'2026-12-01','sale',-1000,-480000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(7,8,1,1,'2026-12-03','return_sale',2000,300000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(8,9,1,1,'2026-11-30','purchase',10000,1500000);
INSERT OR IGNORE INTO stock_movements(id,document_id,product_id,warehouse_id,date,kind,qty_delta_milli,value_delta) VALUES(9,9,2,1,'2026-11-30','purchase',4000,1200000);
-- stock_balances: 3 rows
INSERT OR IGNORE INTO stock_balances(product_id,warehouse_id,qty_milli,value) VALUES(1,1,70000,10500000);
INSERT OR IGNORE INTO stock_balances(product_id,warehouse_id,qty_milli,value) VALUES(2,1,18000,5400000);
INSERT OR IGNORE INTO stock_balances(product_id,warehouse_id,qty_milli,value) VALUES(3,1,4000,1920000);
-- journal_entries: 15 rows
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(1,1,'2026-11-22','مانده افتتاحیه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(2,2,'2026-11-22','مانده افتتاحیه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(3,3,'2026-11-22','افتتاحیه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(4,4,'2026-11-22','افتتاحیه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(5,5,'2026-11-22','افتتاحیه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(6,6,'2026-12-01','فروش کالا',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(7,6,'2026-12-01','تسویه نقدی',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(8,7,'2026-12-02','دریافت وجه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(9,8,'2026-12-03','عدم نیاز',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(10,9,'2026-11-30','خرید کالا',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(11,10,'2026-12-02','پرداخت وجه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(12,12,'2026-11-22','اجاره فروشگاه',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(13,13,'2026-11-26','درآمد خدمات جانبی',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(14,14,'2026-12-22','ثبت چک',NULL,'2026-12-04 16:25:37');
INSERT OR IGNORE INTO journal_entries(id,document_id,date,note,reversal_of,created_at) VALUES(15,15,'2027-01-05','ثبت چک',NULL,'2026-12-04 16:25:37');
-- journal_lines: 34 rows
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(1,1,3,5000000,0,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(2,1,9,0,5000000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(3,2,9,8000000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(4,2,6,0,8000000,2,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(5,3,4,9300000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(6,3,9,0,9300000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(7,4,4,4800000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(8,4,9,0,4800000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(9,5,4,2400000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(10,5,9,0,2400000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(11,6,3,2500000,0,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(12,6,10,0,2500000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(13,6,13,1680000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(14,6,4,0,1680000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(15,7,1,1000000,0,NULL,2);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(16,7,3,0,1000000,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(17,8,1,500000,0,NULL,2);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(18,8,3,0,500000,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(19,9,11,500000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(20,9,3,0,500000,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(21,9,4,300000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(22,9,13,0,300000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(23,10,4,2700000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(24,10,6,0,2700000,2,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(25,11,6,1000000,0,2,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(26,11,1,0,1000000,NULL,1);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(27,12,14,6000000,0,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(28,12,1,0,6000000,NULL,2);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(29,13,1,500000,0,NULL,1);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(30,13,12,0,500000,NULL,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(31,14,2,5000000,0,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(32,14,3,0,5000000,1,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(33,15,6,8000000,0,2,NULL);
INSERT OR IGNORE INTO journal_lines(id,journal_id,account_id,debit,credit,contact_id,cash_account_id) VALUES(34,15,7,0,8000000,2,NULL);
-- payments: 2 rows
INSERT OR IGNORE INTO payments(id,document_id,contact_id,cash_account_id,is_receipt,amount,date) VALUES(1,7,1,2,1,500000,'2026-12-02');
INSERT OR IGNORE INTO payments(id,document_id,contact_id,cash_account_id,is_receipt,amount,date) VALUES(2,10,2,1,0,1000000,'2026-12-02');
-- payment_allocations: 2 rows
INSERT OR IGNORE INTO payment_allocations(id,payment_id,document_id,amount) VALUES(1,1,6,500000);
INSERT OR IGNORE INTO payment_allocations(id,payment_id,document_id,amount) VALUES(2,2,9,1000000);
-- cheques: 2 rows
INSERT OR IGNORE INTO cheques(id,document_id,contact_id,is_received,number,bank,amount,due_date,status) VALUES(1,14,1,1,'8214','ملت',5000000,'2026-12-22','open');
INSERT OR IGNORE INTO cheques(id,document_id,contact_id,is_received,number,bank,amount,due_date,status) VALUES(2,15,2,0,'9211','ملت',8000000,'2027-01-05','open');
-- audit_logs: 15 rows
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(1,'2026-12-04 16:25:37','مدیر','مانده افتتاحیه',1,'');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(2,'2026-12-04 16:25:37','مدیر','مانده افتتاحیه',2,'');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(3,'2026-12-04 16:25:37','مدیر','تعدیل موجودی',3,'افتتاحیه');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(4,'2026-12-04 16:25:37','مدیر','تعدیل موجودی',4,'افتتاحیه');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(5,'2026-12-04 16:25:37','مدیر','تعدیل موجودی',5,'افتتاحیه');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(6,'2026-12-04 16:25:37','مدیر','ثبت قطعی',6,'فروش کالا');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(7,'2026-12-04 16:25:37','مدیر','دریافت',7,'');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(8,'2026-12-04 16:25:37','مدیر','ثبت قطعی',8,'عدم نیاز');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(9,'2026-12-04 16:25:37','مدیر','ثبت قطعی',9,'خرید کالا');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(10,'2026-12-04 16:25:37','مدیر','پرداخت',10,'');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(11,'2026-12-04 16:25:37','مدیر','پیش‌نویس',11,'پیش‌فاکتور');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(12,'2026-12-04 16:25:37','مدیر','هزینه',12,'اجاره فروشگاه');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(13,'2026-12-04 16:25:37','مدیر','درآمد',13,'درآمد خدمات جانبی');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(14,'2026-12-04 16:25:37','مدیر','ثبت چک',14,'8214');
INSERT OR IGNORE INTO audit_logs(id,at,actor,action,document_id,detail) VALUES(15,'2026-12-04 16:25:37','مدیر','ثبت چک',15,'9211');
COMMIT;
