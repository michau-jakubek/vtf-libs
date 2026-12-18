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
    auto r = std::make_tuple(INVALID_SIZE_T, A.size(), B.size());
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

bool sameMatrices(
	add_cref<std::vector<float>> A,
	add_cref<std::vector<float>> B,
	uint32_t rowWidth, float eps)
{
	return std::get<0>(diffMatrices(A, B, rowWidth, eps)) == 0;
}

void loadMatrix(
	span::span<float> rowMajorMatrix,
	add_cref<span::span<const float>> sourceData,
	const std::size_t rows, const std::size_t cols,
	const std::size_t stride, bool colMajor,
	const std::size_t sourceOffset)
{
	if (colMajor)
	{
		for (std::size_t n = 0; n < cols; ++n)
		{
			const std::size_t offset = sourceOffset + n * stride;
			for (std::size_t m = 0; m < rows; ++m)
				rowMajorMatrix.at(m * cols + n) = sourceData.at(offset + m);
		}
	}
	else
	{
		for (std::size_t m = 0; m < rows; ++m)
		{
			const std::size_t offset = sourceOffset + m * stride;
			for (std::size_t n = 0; n < cols; ++n)
				rowMajorMatrix.at(m * cols + n) = sourceData.at(offset + n);
		}
	}
}

std::vector<float> loadMatrix(
	add_cref<span::span<const float>> sourceData,
	const std::size_t rows, const std::size_t cols,
	const std::size_t stride, bool colMajor,
	const std::size_t sourceOffset)
{
	std::vector<float> rowMajorMatrix(rows * cols);
	loadMatrix(span::make_span(rowMajorMatrix),
		sourceData, rows, cols, stride, colMajor, sourceOffset);
	return rowMajorMatrix;
}

void storeMatrix(
	span::span<const float> rowMajorMatrix,
	// assume that data can accomodate at least
	// destinationOffset + ((colMajor ? cols : rows) * stride)
	add_ref<span::span<float>> destinationData,
	const std::size_t rows, const std::size_t cols,
	const std::size_t stride, bool colMajor,
	const std::size_t destinationOffset)
{
	if (colMajor)
	{
		for (std::size_t n = 0; n < cols; ++n)
		{
			const std::size_t offset = destinationOffset + n * stride;
			for (std::size_t m = 0; m < rows; ++m)
				destinationData.at(offset + m) = rowMajorMatrix.at(m * cols + n);
		}
	}
	else
	{
		for (std::size_t m = 0; m < rows; ++m)
		{
			const std::size_t offset = destinationOffset + m * stride;
			for (std::size_t n = 0; n < cols; ++n)
				destinationData.at(offset + n) = rowMajorMatrix.at(m * cols + n);
		}
	}
}

std::vector<float> makeIdentityMatrix(uint32_t M, uint32_t N, float diag)
{
	std::vector<float> x(M * N, 0.0f);
	for (uint32_t i = 0; i < M; ++i)
		for (uint32_t j = 0; j < N; ++j)
			if (i == j) x[i * N + j] = diag;
	return x;
}

std::vector<float> transposeMatrix(
	add_cref<std::vector<float>> mat,
	const std::size_t rows, const std::size_t cols)
{
    std::vector<float> result(mat.size());

    for (std::size_t r = 0; r < rows; ++r)
    {
        for (std::size_t c = 0; c < cols; ++c)
        {
            result.at(c * rows + r) = mat.at(r * cols + c);
        }
    }

    return result;
}

std::vector<float> rearrangeMatrix(
	add_cref<std::vector<float>> mat,
	const std::size_t rows, const std::size_t cols,
	bool matIsColumnMajor)
{
	std::vector<float> res(rows * cols);
	if (matIsColumnMajor)
	{
		for (std::size_t c = 0; c < cols; ++c)
		{
			for (std::size_t r = 0; r < rows; ++r)
				res.at(r * cols + c) = mat.at(c * rows + r);
		}
	}
	else
	{
		for (std::size_t r = 0; r < rows; ++r)
		{
			for (std::size_t c = 0; c < cols; ++c)
				res.at(c * rows + r) = mat.at(r * cols + c);
		}
	}
	return res;
}

template<class ElemType> void getTileMatrix(
	add_cref<std::vector<ElemType>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_ref<std::vector<ElemType>> tile)
{
	tile.resize(tile_height * tile_width);

	for (std::size_t i = 0; i < tile_height; ++i)
	{ // i = a row inside the tile
		const std::size_t global_r = tile_r * tile_height + i;

		for (std::size_t j = 0; j < tile_width; ++j)
		{ // j = a column inside the tile
			const std::size_t global_c = tile_c * tile_width + j;

			// Store from a tile (stride = tile_width) to matrix A (stride = A_width)
			tile.at(i * tile_width + j) = A.at(global_r * A_width + global_c);
		}
	}
}

// LD - leading dimension, Z-order/Marton
// BLAS, LAPACK, Fortran, Matlan, R, Julia
template <class ElemType> void setTileMatrix(
	add_ref<std::vector<ElemType>> A, std::size_t A_width,
	std::size_t tile_r, std::size_t tile_c,
	std::size_t tile_height, std::size_t tile_width,
	add_cref<std::vector<ElemType>> tile)
{
	for (std::size_t i = 0; i < tile_height; ++i)
	{ // i = a row inside the tile
		const std::size_t global_r = tile_r * tile_height + i;

		for (std::size_t j = 0; j < tile_width; ++j)
		{ // j = a column inside the tile
			const std::size_t global_c = tile_c * tile_width + j;

			// Store from a tile (stride = tile_width) to matrix A (stride = A_width)
			A.at(global_r * A_width + global_c) = tile.at(i * tile_width + j);
		}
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
