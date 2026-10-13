#include "vtfMatrix.hpp"

namespace vtf
{

template<> void translate<Mat3> (Mat3& mat, typename MatE<Mat3>::VecY const& vec)
{
	mat = {	1, 0, vec[0],
			0, 1, vec[1],
			0, 0,     1 };
}
template<> void translate<Mat4> (Mat4& mat, typename MatE<Mat4>::VecY const& vec)
{
	mat = {	1, 0, 0, vec[0],
			0, 1, 0, vec[1],
			0, 0, 1, vec[2],
			0, 0, 0,     1 };
}
template<> void scale<Mat3> (Mat3& mat, typename MatE<Mat3>::VecY const& s)
{
	mat = {	s[0],	0,	  0,
			  0,  s[1],	  0,
			  0,	0,	  1 };
}
template<> void scale<Mat4> (Mat4& mat, typename MatE<Mat4>::VecY const& s)
{
	mat = {	s[0],	0,	  0,	0,
			  0,  s[1],	  0,	0,
			  0,	0,	s[2],	0,
			  0,	0,	  0,	1 };
}
template<> void rotate<Mat3> (Mat3& mat, typename MatE<Mat3>::VecY const& angle)
{
	typedef typename MatE<Mat3>::type T;
	auto sz = std::sin(angle[2] * PI<T>);
	auto cz = std::cos(angle[2] * PI<T>);
	auto sy = std::sin(angle[1] * PI<T>);
	auto cy = std::cos(angle[1] * PI<T>);
	auto sx = std::sin(angle[0] * PI<T>);
	auto cx = std::cos(angle[0] * PI<T>);

	Mat3 matZ({
		 cz,  -sz,   0,
		 sz,   cz,   0,
		  0,    0,   1
	});
	Mat3 matY({
		 cy,   0,   sy,
		  0,   1,    0,
		-sy,   0,   cy
	});
	Mat3 matX({
		 1,    0,    0,
		 0,   cx,  -sx,
		 0,   sx,   cx
	});

	mat = matZ * matY * matX;
}
template<> void rotate<Mat4> (Mat4& mat, typename MatE<Mat4>::VecY const& angle)
{
	typedef typename MatE<Mat3>::type T;
	auto sz = std::sin(angle[2] * PI<T>);
	auto cz = std::cos(angle[2] * PI<T>);
	auto sy = std::sin(angle[1] * PI<T>);
	auto cy = std::cos(angle[1] * PI<T>);
	auto sx = std::sin(angle[0] * PI<T>);
	auto cx = std::cos(angle[0] * PI<T>);

	Mat4 matZ({
		 cz,  -sz,   0,   0,
		 sz,   cz,   0,   0,
		 0,     0,   1,   0,
		 0,     0,   0,   1
	});
	Mat4 matY({
		 cy,   0,   sy,   0,
		  0,   1,    0,   0,
		-sy,   0,   cy,   0,
		  0,   0,    0,   1
	});
	Mat4 matX({
		 1,    0,    0,   0,
		 0,   cx,  -sx,   0,
		 0,   sx,   cx,   0,
		 0,    0,    0,   1
	});

	mat = matZ * matY * matX;
}

namespace naive_matrix
{

std::vector<float> mulMatrices(
	add_cref<std::vector<float>> A,
	add_cref<std::vector<float>> B,
	const uint32_t reductionWidth)
{
	ASSERTMSG(reductionWidth != 0 && A.size() != 0 && B.size() != 0,
		"reductionWidth:", reductionWidth,
		", A.size():", A.size(), ", B.size():", B.size());
	ASSERTMSG(A.size() % reductionWidth == 0, "A.size():", A.size(), ", reductionWidth:", reductionWidth);
	ASSERTMSG(B.size() % reductionWidth == 0, "B.size():", B.size(), ", reductionWidth:", reductionWidth);
	const uint32_t M = static_cast<uint32_t>(A.size() / reductionWidth);
	const uint32_t N = static_cast<uint32_t>(B.size() / reductionWidth);
	const uint32_t K = reductionWidth;
	std::vector<float> R(M * N);

	for (uint32_t row = 0; row < M; ++row) {
		for (uint32_t col = 0; col < N; ++col) {
			float sum = 0.0f;
			for (uint32_t k = 0; k < K; ++k) {
				float a = A[row * K + k];
				float b = B[k * N + col];
				sum += a * b;
			}
			R[row * N + col] = sum;
		}
	}
	return R;
}

std::vector<float> addMatrices(
	add_cref<std::vector<float>> A,
	add_cref<std::vector<float>> B)
{
	const uint32_t N = data_count(A);
	ASSERTION(N == B.size());
	std::vector<float> R(N);
	for (uint32_t i = 0u; i < N; ++i)
		R[i] = A[i] + B[i];
	return R;
}

// Difference count, First different row index, first different column index
std::tuple<size_t, size_t, size_t>
diffMatrices(
	add_cref<std::vector<float>> A,
	add_cref<std::vector<float>> B,
	uint32_t rowWidth, float eps)
{
	auto r = std::make_tuple(INVALID_SIZE_T, INVALID_SIZE_T, INVALID_SIZE_T);
	if (A.size() != B.size())
		return r;
	if (A.size() % rowWidth)
		return r;
	std::get<0>(r) = 0;
	for (size_t i = 0; i < A.size(); ++i)
	{
		if (std::fabs(A[i] - B[i]) >= eps)
		{
			std::get<0>(r) += 1u;
			if (std::get<0>(r) == 1u)
			{
				std::get<1>(r) = i / rowWidth;
				std::get<2>(r) = i % rowWidth;
			}
		}
	}
	return r;
}

std::vector<float> makeIdentityMatrix(uint32_t M, uint32_t N, float diag)
{
	std::vector<float> x(M * N, 0.0f);
	for (uint32_t i = 0; i < M; ++i)
		for (uint32_t j = 0; j < N; ++j)
			if (i == j) x[i * N + j] = diag;
	return x;
}

template<class ElemType> void getTileMatrix(
	add_cref<std::vector<ElemType>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<ElemType>> tile)
{
	tile.resize(tile_height * tile_width);

	//for (std::size_t i = 0; i < tile_height; ++i) {        // i = tile row
	//	const std::size_t global_r = tile_r * tile_height + i;

	//	for (std::size_t j = 0; j < tile_width; ++j) {     // j = tile column
	//		const std::size_t global_c = tile_c * tile_width + j;

	//		tile[i * tile_width + j] = A[global_r * A_width + global_c];
	//	}
	//}
	for (std::size_t i = 0; i < tile_height; ++i) {        // i = tile row
		for (std::size_t j = 0; j < tile_width; ++j)       // j = tile column
			tile[i * tile_width + j] = A[(tile_r + i) * A_width + tile_c + j];
	}
}

template<class ElemType> void setTileMatrix(
	add_ref<std::vector<ElemType>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<ElemType>> tile)
{
	//for (std::size_t i = 0; i < tile_height; ++i) {        // i = a row inside the tile
	//	const std::size_t global_r = tile_r * tile_height + i;

	//	for (std::size_t j = 0; j < tile_width; ++j) {     // j = a column inside the tile
	//		std::size_t global_c = tile_c * tile_width + j;

	//		// Store from a tile (stride = tile_width) to matrix A (stride = A_width)
	//		A[global_r * A_width + global_c] = tile[i * tile_width + j];
	//	}
	//}
	for (std::size_t i = 0; i < tile_height; ++i) {        // i = tile row
		for (std::size_t j = 0; j < tile_width; ++j)       // j = tile column
			A[(tile_r + i) * A_width + tile_c + j] = tile[i * tile_width + j];
	}
}

template void getTileMatrix<uint32_t>(
	add_cref<std::vector<uint32_t>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<uint32_t>> tile);
template void getTileMatrix<float>(
	add_cref<std::vector<float>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<float>> tile);
template void getTileMatrix<Float16>(
	add_cref<std::vector<Float16>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<Float16>> tile);
template void getTileMatrix<double>(
	add_cref<std::vector<double>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<double>> tile);

template void setTileMatrix<uint32_t>(
	add_ref<std::vector<uint32_t>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<uint32_t>> tile);
template void setTileMatrix<float>(
	add_ref<std::vector<float>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<float>> tile);
template void setTileMatrix<Float16>(
	add_ref<std::vector<Float16>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<Float16>> tile);
template void setTileMatrix<double>(
	add_ref<std::vector<double>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<double>> tile);

} // namespace naive_matrix

} // namespace vtf
