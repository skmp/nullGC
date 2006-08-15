using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Data;
using System.Drawing;
using System.Text;
using System.Windows.Forms;

namespace nullGC_ohv
{
    public partial class Form1 : Form
    {
        struct OpInfo
        {
            public string Original;
            public string Name;
            public string Dissasm;
            public uint function;
            public uint mask;
            public uint key;
            public uint id;

            string hexstr(uint v)
            {
                string rv = Convert.ToString(v, 16);
                
                return "0x" + rv.PadLeft(8, '0');
            }

            public void AppendTo_oplist(StringBuilder sb)
            {
                sb.Append("{");
                sb.Append(function.ToString().PadRight(2));
                sb.Append("    ,opcd(");
                sb.Append((Name+")").Replace(".","_dot").PadRight(18));
                sb.Append(",");
                sb.Append(hexstr(mask | 0xFC000000));
                sb.Append("    ,");
                sb.Append(hexstr(key | (function<<26)));
                sb.Append("    ,\"");
                sb.Append((Dissasm + "\"").PadRight(20));
                sb.Append("}");
            }
            public void AppendTo_opcodehanlder(StringBuilder sb)
            {
                ////mtfsb1x 1 1 1 1 1 1 crbD 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 1 1 0 Rc
                //cpu_op(mtfsb1x)
                //{
	            //    i_nimp("mtfsb1x",op);
                //}

                sb.Append("//");
                sb.Append(Original);
                sb.Append("\r\n");

                sb.Append("cpu_op(");
                sb.Append((Name + ")").Replace(".", "_dot"));
                sb.Append("\r\n{\r\n\t");
                sb.Append("i_nimp(");
                sb.Append("\"" + Dissasm + "\", op);\r\n}\r\n");
            }
            public void hand_name(StringBuilder sb)
            {
                sb.Append("opcd(");
                sb.Append((Name + ")").Replace(".", "_dot"));
            }

            internal string hand_name()
            {
                StringBuilder sb=new StringBuilder();
                hand_name(sb);
                return sb.ToString();
            }
        }
        public Form1()
        {
            InitializeComponent();
        }
        string input;
        private void Form1_Load(object sender, EventArgs e)
        {
            DecodeAll();
        }

        OpInfo[] ops;
        void DecodeAll()
        {
            Console.Clear();
            input = textBox1.Text;
            string[] lines = input.Split(new string[] { "\r\n" }, StringSplitOptions.RemoveEmptyEntries);
            ops = new OpInfo[lines.Length];

            if (lines.Length != 222)
                Console.WriteLine((lines.Length - 222).ToString() + " diference on opcode count expected");
            for (uint i = 0; i < lines.Length; i++)
            {
                ops[i] = decodetext(lines[i], (int)i);
                ops[i].Original = lines[i];
                ops[i].id = i;
            }
            Console.WriteLine("Finished pasring opcodes\n");

           
        }
        private OpInfo decodetext(string p,int ci)
        {
            OpInfo rv= new OpInfo();
            string[] tokens=p.Split(' ');
            rv.Name = tokens[0];

            for (int i=0;i<6;i++)
            {
                rv.function|= (uint)(Convert.ToInt32(tokens[1+i])<<(5-i));
            }
            int bc = 26;
            int ic = 7;
            uint bs = 0;
            uint tp = 0;
            uint vl = 0;
            rv.Dissasm = rv.Name;

            while (bc!=0)
            {
                if (ic == tokens.Length)
                {
                    Console.WriteLine(tokens[0] + " bit underrun" + percent(ci));
                    goto exit_test;
                }
                getdfi(tokens[ic], ref bs, ref tp, ref vl);
                ic++;
                bc -= (int)bs;
                if (tp == 1)
                {
                    //key bits
                    rv.key |= (vl << bc);
                    rv.mask |= (ones((int)bs) << bc);    
                }
                if (bc < 0)
                {
                    Console.WriteLine(tokens[0] + " bit overrun" + percent(ci));
                    goto exit_test;
                }
            }

            exit_test:
            if (ic != tokens.Length )
                Console.WriteLine(tokens[0] + " bad endocing " + percent(ci));
            if ((rv.mask & rv.key) != rv.key)
                Console.WriteLine(tokens[0] + " mask/key generated" + percent(ci));
            return rv;
        }
        private string percent(int v)
        {
            return "at " + ((v * 100) / 221).ToString() + "%";
        }

        private uint ones(int bs)
        {
            return (uint)((1 << bs) - 1);
        }

        private void getdfi(string p, ref uint bs, ref uint tp, ref uint vl)
        {
            if (p == "0")
            {
                bs = 1;
                tp = 1;
                vl = 0;
            }
            else if (p == "1")
            {
                bs = 1;
                tp = 1;
                vl = 1;
            }
            else if (p == "00000")
            {
                bs = 5;
                tp = 1;
                vl = 0;
            }
            else if (p == "00")
            {
                bs = 2;
                tp = 1;
                vl = 0;
            }
            else if (p == "000")
            {
                bs = 3;
                tp = 1;
                vl = 0;
            }
            else if (p == "0000")
            {
                bs = 3;
                tp = 1;
                vl = 0;
            }
            else if (p == "TO" || p == "A" || p == "D" || p == "BO" || p == "BI" ||
                    p == "S" || p == "B" || p == "SH" || p == "crbB" || p == "crbA" ||
                    p == "MB" || p == "ME" || p == "NB" || p == "ME" || p == "ME" || p =="C" ||
                    p=="crbD")
            {
                bs = 5;
                tp = 0;
                vl = 0;
            }
            else if (p == "crfD" || p == "i" || p =="crfS")
            {
                bs = 3;
                tp = 0;
                vl = 0;
            }
            else if (p == "SIMM" || p == "UIMM" || p == "d")
            {
                bs = 16;
                tp = 0;
                vl = 0;
            }
            else if (p == "Rc" || p == "OE" || p == "LK" || p == "AA" || p=="w" || p == "L")
            {
                bs = 1;
                tp = 0;
                vl = 0;
            }
            else if (p == "BD")
            {
                bs = 16-2;
                tp = 0;
                vl = 0;
            }
            else if (p == "LI")
            {
                bs = 24;
                tp = 0;
                vl = 0;
            }
            else if (p == "CRM" || p == "FM")
            {
                bs = 8;
                tp = 0;
                vl = 0;
            }
            else if (p == "SR")
            {
                bs = 4;
                tp = 0;
                vl = 0;
            }
            else if (p == "spr" || p == "tbr")
            {
                bs = 10;
                tp = 0;
                vl = 0;
            }
            else if (p == "IMM")
            {
                bs = 4;
                tp = 0;
                vl = 0;
            }
            else if (p == "d12")
            {
                bs = 12;
                tp = 0;
                vl = 0;
            }
            else
            {
                Console.WriteLine("Bit Field " + p + " unkwon\n");
            }
        }

        private void textBox1_TextChanged(object sender, EventArgs e)
        {
            DecodeAll();
        }
        void textBox1_MouseClick(object sender, System.Windows.Forms.MouseEventArgs e)
        {
            Text = (textBox1.SelectionStart *100 / textBox1.Text.Length).ToString();
        }

     
        string ver = "1.1.2";

        private void button1_Click(object sender, EventArgs e)
        {
            StringBuilder sb = new StringBuilder();
            for (uint i = 0; i < ops.Length; i++)
            {
                sb.Append("\t");
                ops[i].AppendTo_oplist(sb);
                sb.Append(",");
                sb.Append("\t\t\t//" + ops[i].Original);
                sb.Append("\r\n");
            }
            sb.Append("//Generated by nullGC Opcode Helper/Verifyer v " + ver);
            textBox2.Text = sb.ToString();
        }

        private void button2_Click(object sender, EventArgs e)
        {
            StringBuilder sb2 = new StringBuilder();
            for (uint i = 0; i < ops.Length; i++)
            {
                ops[i].AppendTo_opcodehanlder(sb2);
                sb2.Append("\r\n");
            }

            sb2.Append("//Generated by nullGC Opcode Helper/Verifyer v " + ver);
            textBox3.Text = sb2.ToString();
        }
        StringBuilder CodeLALA;
        
        private void button3_Click(object sender, EventArgs e)
        {
            CodeLALA = new StringBuilder();
            AddCode("//Generated by nullGC Opcode Helper/Verifyer v " + ver + "\r\n");
            
            List<OpInfo>[] lists = new List<OpInfo>[64];
            for (int i = 0; i < 64; i++)
                lists[i] = new List<OpInfo>();

            for (int i = 0; i < ops.Length; i++)
            {
                lists[ops[i].function].Add(ops[i]);
            }

            StringBuilder sb = new StringBuilder();
            sb.Append("opcode_handlerFP* opcd(opPtr)[64] =\r\n{\r\n");
            
            for (uint i = 0; i < 64; i++)
            {
                sb.Append("\t");
                sb.Append(GenerateSub(lists[i], 0, 0x3FFFFFF, 0x3FFFFFF, i));
                if (i!=63)
                    sb.Append(",");
                sb.Append("\r\n");
            }
            sb.Append("\r\n};\r\n");

            AddCode(sb.ToString());

            AddCode("//Generated by nullGC Opcode Helper/Verifyer v " + ver);

            string rv = CodeLALA.ToString();
            textBox4.Text = rv;

            Console.WriteLine("Code size : " + (rv.Length / 1024).ToString() + " kbytes");
            
        }
        string hexstr(uint v)
        {
            string rv = Convert.ToString(v, 16);

            return "0x" + rv.PadLeft(8, '0');
        }
        void AddCode(string code)
        {
            CodeLALA.Append(code);
        }
        string f_header(StringBuilder sb, uint funct, uint matched, uint not_matched, uint msiasd)
        {
            string rv = "opcd(cpu_decode" + funct.ToString() + "_" + hexstr(matched) + "_" + hexstr(not_matched) + "_" + hexstr(msiasd) + ")";
            sb.Append("cpu_decode_function(" + rv + ")");
            return rv;
        }
        string GenerateSub(List<OpInfo> opcds, uint matched, uint not_matched, uint matvmix,uint funct)
        {
            uint comon_mask = not_matched;
            foreach (OpInfo op in opcds)
            {
                comon_mask &= op.mask;
            }

            //Olny one handler , or Error
            if (comon_mask == 0)
            {
                if (opcds.Count != 1)
                {
                    Console.WriteLine("comon_mask == 0 && opcds.Count!=1");
                    return "die++ERROR";
                }
                else if (opcds.Count == 0)
                    return "opcd(i_nimp)";
                else
                    return opcds[0].hand_name();
            }
            //no handler , or Error
            else if (comon_mask == not_matched)
            {
                if (opcds.Count >1)
                {
                    Console.WriteLine("comon_mask == " + hexstr(not_matched) + " && opcds.Count>1");
                    return "die++ERROR";
                }

                if (opcds.Count == 0)
                    return "opcd(i_nimp)";
                else
                {
                    StringBuilder sb = new StringBuilder();
                    string rv = f_header(sb, funct, matched, not_matched,matvmix);
                    sb.Append("\r\n");
                    sb.Append("{\r\n");
                    sb.Append("\tif ( (opcode&" + hexstr(opcds[0].mask) + ")==" + hexstr(opcds[0].key) + ")\r\n");
                    sb.Append("\t{\r\n");

                    sb.Append("\t\tcall_op(");
                    opcds[0].hand_name(sb);
                    sb.Append(");\r\n");
                    
                    sb.Append("\t}\r\n");
                    sb.Append("\telse\r\n");
                    sb.Append("\t{\r\n");
                    sb.Append("\t\tcall_op(opcd(i_nimp));\r\n");
                    sb.Append("\t}\r\n");

                    sb.Append("}\r\n");

                    AddCode(sb.ToString());
                    return rv;
                }
            }
            else
            {
                //find bigest space and do lut there
                Console.WriteLine("comon_mask =" + hexstr(comon_mask));
                int start_bit = 0, bit_count = 0;
                FindLargestLUTArea(comon_mask, ref start_bit, ref bit_count);

                uint ev = (uint)((1 << bit_count));
                uint em = (uint)((1 << bit_count) - 1);

                if ((opcds.Count * 100 / ev) >1 && ((opcds.Count > 4) || ((ev < opcds.Count))))
                {

                    uint match_more_bits = (uint)(((1 << bit_count) - 1) << start_bit);
                    uint match_no_more_bits = (uint)(~match_more_bits);

                    List<OpInfo>[] lists = new List<OpInfo>[ev];
                    for (int i = 0; i < ev; i++)
                        lists[i] = new List<OpInfo>();

                    for (int i = 0; i < opcds.Count; i++)
                    {
                        lists[(opcds[i].key >> start_bit) & em].Add(opcds[i]);
                    }

                    StringBuilder sb = new StringBuilder();
                    sb.Append("//" + ev.ToString() + " e " + opcds.Count.ToString() + " m " + (opcds.Count * 100 / ev).ToString() + "% used\r\n");
                    sb.Append("opcode_handlerFP* opcd(opPtr_" + funct.ToString() + "_" + hexstr(matched) + "_" + hexstr(not_matched) + "_" + hexstr(matvmix) + ")[] =\r\n{\r\n");

                    for (uint i = 0; i < ev; i++)
                    {
                        sb.Append("\t");
                        sb.Append(GenerateSub(lists[i], matched | match_more_bits, not_matched & match_no_more_bits, matvmix & ((uint)(~(match_more_bits * i))), funct));
                        if (i != (ev - 1))
                            sb.Append(",");
                        sb.Append("\r\n");
                    }
                    sb.Append("\r\n};\r\n");

                    AddCode(sb.ToString());
                    StringBuilder sb2 = new StringBuilder();
                    string rv = f_header(sb2, funct, matvmix, not_matched, matvmix);
                    sb2.Append("\r\n{\r\n");
                    sb2.Append("\tcall_op(opcd(opPtr_" + funct.ToString() + "_" + hexstr(matched) + "_" + hexstr(not_matched) + "_" + hexstr(matvmix) + ")[ ((opcode>>" + start_bit + ") & " + em + ")]);");
                    sb2.Append("\r\n}\r\n");
                    AddCode(sb2.ToString());
                    return rv;
                }
                else
                {
                    StringBuilder sb = new StringBuilder();
                    sb.Append("//" + ev.ToString() + " e " + opcds.Count.ToString() + " m " + (opcds.Count * 100 / ev).ToString() + "% used\r\n");
                    string rv = f_header(sb, funct, matched, not_matched, matvmix);
                    sb.Append("\r\n");
                    sb.Append("{\r\n");
                    sb.Append("\tif ( (opcode&" + hexstr(opcds[0].mask) + ")==" + hexstr(opcds[0].key) + ")\r\n");
                    sb.Append("\t{\r\n");

                    sb.Append("\t\tcall_op(");
                    opcds[0].hand_name(sb);
                    sb.Append(");\r\n");

                    sb.Append("\t}\r\n");
                    for (int i = 1; i < opcds.Count; i++)
                    {
                        sb.Append("\telse if ( (opcode&" + hexstr(opcds[i].mask) + ")==" + hexstr(opcds[i].key) + ")\r\n");
                        sb.Append("\t{\r\n");

                        sb.Append("\t\tcall_op(");
                        opcds[i].hand_name(sb);
                        sb.Append(");\r\n");
                        sb.Append("\t}\r\n");
                        
                    }
                    /*
                    if (ev == opcds.Count && false==true)   --  we need to detect both's space :)
                    {
                        sb.Append("\t//All cases covered [e==m]\r\n\t//[debug]:ensure that nothing comes here\r\n");
                        sb.Append("\tverify(false);\r\n");
                    }
                    else
                     */
                    {
                        sb.Append("\telse\r\n");
                        sb.Append("\t{\r\n");
                        sb.Append("\t\tcall_op(opcd(i_nimp));\r\n");
                        sb.Append("\t}\r\n");
                    }

                    sb.Append("}\r\n");

                    AddCode(sb.ToString());
                    return rv;
                }
            }
            return "ERROR NOT FOUND";
        }

        void FindLargestLUTArea(uint full_addr,ref int startb,ref int count)
        {
            bool[] t=new bool[32];
            for (int i = 0; i < 32; i++)
            {
                t[i] = (full_addr & ((uint)(1 << i)))!=0;
            }

            bool found = false;
            startb = 0;
            count = 0;
            int nstartb = 0;
            int ncount = 0;
            for (int i = 0; i < 32; i++)
            {
                if (t[i])
                {
                    if (!found)
                    {
                        found = true;
                        nstartb = i;
                        ncount = 1;
                    }
                    else
                        ncount++;
                }
                else
                {
                    if (found)
                    {
                        found = false;
                        if (ncount > count)
                        {
                            count = ncount;
                            startb = nstartb;
                        }
                    }
                }
            }

            if (count == 0 && count == 0)
            {
                Console.WriteLine("FAILED to find a max range : " + hexstr(full_addr));
            }
            else
            {
                Console.WriteLine("max range found: bit "  + startb.ToString() + " , " + (1<<count).ToString() + " entrys");
                uint hv = (uint)(((1 << count) - 1) << startb);
                uint aiv = ((~hv) & full_addr);
                Console.WriteLine("hex value : " + hexstr(hv) + " aiv value = " + aiv.ToString());
                if (aiv==0)
                    Console.WriteLine("No more decode levels");

            }
        }

        private void button4_Click(object sender, EventArgs e)
        {
            StringBuilder sb = new StringBuilder();
            sb.Append("enum OpcodeIDs \r\n{\r\n");
            for (uint i = 0; i < ops.Length; i++)
            {
                sb.Append("\topcd(");
                sb.Append(ops[i].Name);
                sb.Append(")");
                if (i!=(ops.Length-1))
                    sb.Append(",");
                sb.Append("\t\t\t//" + ops[i].Original);
                sb.Append("\r\n");
            }
            sb.Append("};\r\n");
            sb.Append("//Generated by nullGC Opcode Helper/Verifyer v " + ver);
            textBox5.Text = sb.ToString();
        }

    }
}