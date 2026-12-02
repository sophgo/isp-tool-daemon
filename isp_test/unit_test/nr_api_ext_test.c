/*
 * nr_api_ext_test.c — NR（降噪）家族 API roundtrip 测试，补 daemon 套件覆盖缺口。
 *
 * NOTE: 本文件放在 unit_test/（手写区）：api_test 目录下的 .c 由
 * module_param/isp_module_param_mars3.xlsx 经 code_gen/gen_module_api_test.py
 * 自动生成、重生成会覆盖，不要手写进那个目录；本文件经 reg_api_test_fn()
 * constructor 注册进套件 1。
 *
 * 覆盖的 API（均声明于 cvi_mpi/include/isp/cvi_isp.h，实现见
 * cvi_mpi/modules/isp/cv184x/isp/src/cvi_isp_comm.c）：
 *   - CVI_ISP_SetNoiseProfileAttr / CVI_ISP_GetNoiseProfileAttr
 *       ISP_CMOS_NOISE_CALIBRATION_S（cvi_comm_sns.h）为纯标定表
 *       （CVI_FLOAT [16][4][2]），无安全标量域可改，做 identity roundtrip。
 *   - CVI_TEAISP_BNR_SetNoiseProfileAttr / CVI_TEAISP_BNR_GetNoiseProfileAttr
 *       TEAISP_BNR_NP_S（cvi_comm_isp.h）为纯 float 表（[2][16]），同上做
 *       identity roundtrip。
 *   - CVI_TEAISP_BNR_SetAttr / CVI_TEAISP_BNR_GetAttr
 *       改 UpdateInterval（有效范围 [0x1, 0xFF] 内 ±1 微调，只影响参数刷新
 *       节奏，不影响画质），全结构 memcmp 校验后恢复原值。
 *   - CVI_ISP_SetModuleEnAttr / CVI_ISP_GetModuleEnAttr
 *       该结构含 NR 模块使能位 Bnr/Tnr/Cnr；只翻转 Cnr 一位（等效于既有
 *       CNR Enable 用例的模块级开关），全结构 memcmp 校验后恢复原值。
 *
 * 说明：YNR 全家族、CNRMotionNR、TNR 新拆分 attr（NoiseModel/LumaMotion/
 * Ghost/MtPrt/MotionAdapt）在 CV184X 头文件中不存在，本文件不覆盖；
 * TNR 老 attr（TNRAttr/MvAttr/PsAttr/NrAttr）已由 TNR_api_test.c 覆盖。
 *
 * 测试模式：Get 原值 -> 改一个安全字段（或原值整表回写）-> Set ->
 * VD 等帧（ISP_VD_BE_END）-> Get -> memcmp 校验读回一致 -> 恢复原值 ->
 * VD 等帧 -> 再次校验。不断言任何硬编码默认值。
 */

#include <string.h>
#include "api_test_main.h"

#define TEST_FAIL(fmt, arg...) printf("[ISP_TEST_FAIL] %s,%d: " fmt, __func__, __LINE__, ##arg)

static int test_NR_NoiseProfileAttr_identity(VI_PIPE ViPipe)
{
	CVI_S32 ret = CVI_SUCCESS;
	ISP_CMOS_NOISE_CALIBRATION_S attr, get;

	ret = CVI_ISP_GetNoiseProfileAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_GetNoiseProfileAttr failed\n");
		return ret;
	}
	// identity roundtrip: attr is a pure calibration table, write it back as-is
	ret = CVI_ISP_SetNoiseProfileAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_SetNoiseProfileAttr failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("identity roundtrip failed at VD wait\n");
		return ret;
	}
	ret = CVI_ISP_GetNoiseProfileAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_GetNoiseProfileAttr readback failed\n");
		return ret;
	}
	if (memcmp(&get, &attr, sizeof(attr)) != 0) {
		TEST_FAIL("identity roundtrip mismatch\n");
		return CVI_FAILURE;
	}
	return CVI_SUCCESS;
}

static void __attribute__((constructor)) reg_test_NR_NoiseProfileAttr_identity(void)
{
	reg_api_test_fn(test_NR_NoiseProfileAttr_identity);
}

static int test_NR_TEAISP_BNRNoiseProfileAttr_identity(VI_PIPE ViPipe)
{
	CVI_S32 ret = CVI_SUCCESS;
	TEAISP_BNR_NP_S attr, get;

	ret = CVI_TEAISP_BNR_GetNoiseProfileAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_GetNoiseProfileAttr failed\n");
		return ret;
	}
	// identity roundtrip: attr is a pure noise-profile float table, write it back as-is
	ret = CVI_TEAISP_BNR_SetNoiseProfileAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_SetNoiseProfileAttr failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("identity roundtrip failed at VD wait\n");
		return ret;
	}
	ret = CVI_TEAISP_BNR_GetNoiseProfileAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_GetNoiseProfileAttr readback failed\n");
		return ret;
	}
	if (memcmp(&get, &attr, sizeof(attr)) != 0) {
		TEST_FAIL("identity roundtrip mismatch\n");
		return CVI_FAILURE;
	}
	return CVI_SUCCESS;
}

static void __attribute__((constructor)) reg_test_NR_TEAISP_BNRNoiseProfileAttr_identity(void)
{
	reg_api_test_fn(test_NR_TEAISP_BNRNoiseProfileAttr_identity);
}

static int test_NR_TEAISP_BNRAttr_UpdateInterval(VI_PIPE ViPipe)
{
	CVI_S32 ret = CVI_SUCCESS;
	TEAISP_BNR_ATTR_S attr, orig, get;

	ret = CVI_TEAISP_BNR_GetAttr(ViPipe, &orig);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_GetAttr failed\n");
		return ret;
	}
	attr = orig;
	// UpdateInterval is RW in [0x1, 0xFF]: nudge by one within the valid range
	attr.UpdateInterval = (orig.UpdateInterval == 255) ? 254 : (CVI_U8)(orig.UpdateInterval + 1);

	ret = CVI_TEAISP_BNR_SetAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_SetAttr failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("roundtrip failed at VD wait\n");
		return ret;
	}
	ret = CVI_TEAISP_BNR_GetAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_GetAttr readback failed\n");
		return ret;
	}
	if (memcmp(&get, &attr, sizeof(attr)) != 0) {
		TEST_FAIL("roundtrip mismatch, UpdateInterval %d != %d\n",
			  (int)get.UpdateInterval, (int)attr.UpdateInterval);
		return CVI_FAILURE;
	}
	// restore original value
	ret = CVI_TEAISP_BNR_SetAttr(ViPipe, &orig);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("restore original value failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("restore failed at VD wait\n");
		return ret;
	}
	ret = CVI_TEAISP_BNR_GetAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_TEAISP_BNR_GetAttr verify-restore failed\n");
		return ret;
	}
	if (memcmp(&get, &orig, sizeof(orig)) != 0) {
		TEST_FAIL("restore mismatch, UpdateInterval %d != %d\n",
			  (int)get.UpdateInterval, (int)orig.UpdateInterval);
		return CVI_FAILURE;
	}
	return CVI_SUCCESS;
}

static void __attribute__((constructor)) reg_test_NR_TEAISP_BNRAttr_UpdateInterval(void)
{
	reg_api_test_fn(test_NR_TEAISP_BNRAttr_UpdateInterval);
}

static int test_NR_ModuleEnAttr_Cnr(VI_PIPE ViPipe)
{
	CVI_S32 ret = CVI_SUCCESS;
	ISP_ModuleEn_ATTR_S attr, orig, get;

	ret = CVI_ISP_GetModuleEnAttr(ViPipe, &orig);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_GetModuleEnAttr failed\n");
		return ret;
	}
	attr = orig;
	// toggle only the CNR enable bit (Bnr/Tnr/Cnr are the NR members of this struct)
	attr.Cnr = orig.Cnr ? CVI_FALSE : CVI_TRUE;

	ret = CVI_ISP_SetModuleEnAttr(ViPipe, &attr);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_SetModuleEnAttr failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("roundtrip failed at VD wait\n");
		return ret;
	}
	ret = CVI_ISP_GetModuleEnAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_GetModuleEnAttr readback failed\n");
		return ret;
	}
	if (memcmp(&get, &attr, sizeof(attr)) != 0) {
		TEST_FAIL("roundtrip mismatch, Cnr %d != %d\n",
			  (int)get.Cnr, (int)attr.Cnr);
		return CVI_FAILURE;
	}
	// restore original value
	ret = CVI_ISP_SetModuleEnAttr(ViPipe, &orig);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("restore original value failed\n");
		return ret;
	}
	ret = CVI_ISP_GetVDTimeOut(ViPipe, ISP_VD_BE_END, 200);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("restore failed at VD wait\n");
		return ret;
	}
	ret = CVI_ISP_GetModuleEnAttr(ViPipe, &get);
	if (ret != CVI_SUCCESS) {
		TEST_FAIL("CVI_ISP_GetModuleEnAttr verify-restore failed\n");
		return ret;
	}
	if (memcmp(&get, &orig, sizeof(orig)) != 0) {
		TEST_FAIL("restore mismatch, Cnr %d != %d\n",
			  (int)get.Cnr, (int)orig.Cnr);
		return CVI_FAILURE;
	}
	return CVI_SUCCESS;
}

static void __attribute__((constructor)) reg_test_NR_ModuleEnAttr_Cnr(void)
{
	reg_api_test_fn(test_NR_ModuleEnAttr_Cnr);
}
